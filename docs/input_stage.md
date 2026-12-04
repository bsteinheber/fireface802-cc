# Front-Eingänge 9–12: Eingangsstufe, Direct Monitoring, Hardwaretest

> **Stand 2026-12-04: am Gerät getestet** mit den Entwicklungspaketen
> `ff802-cc-auto` 0.3.0~dev1 und `ff802-ucm-profile` 0.4.0~dev1 (Abschnitt 4);
> Release v0.6.0 mit `ff802-cc-auto` 0.3.0 (zusätzlich: keine
> Bestätigungsabfrage, Rollback `--rollback-v5`) und `ff802-ucm-profile`
> 0.4.0 ([audio_inputs.md](audio_inputs.md)). Betrifft nur das **ursprüngliche**
> RME Fireface 802 (nicht das 802 FS) im CC-Modus.

## 1. Ausgangslage (Hardwaretest 0.4.0~dev1, Anwender, 2026-12-03)

- Vier Mono-Quellen vorhanden, Zuordnung durch Aufnahmen bestätigt
  (Input 9 → AUX8 … Input 12 → AUX11), `verify PASSED`.
- Bass nacheinander an Input 9–12, RMS: −25,9 / −74,6 / −90,8 / −75,9
  dBFS. PipeWire-Lautstärken 100 % (Input 12: 95 %), nichts stumm.
- Input 9: INST-Anzeige an, über Kopfhörer hörbar, Gain wirkt.
  Input 10: INST-Anzeige aus, Gain ohne erkennbare Wirkung, nicht hörbar.
  Input 11/12 nicht hörbar.

## 2. Erkenntnisse

Kennzeichnung: **[N]** nachgewiesen, **[P]** plausibel/aus Quellen,
**[O]** offen.

### 2.1 Was die Eingangsstufe kann (Quellen)

Quellen: RME „User's Guide Fireface 802“ (Kopie bei manualslib, 112
Seiten, ohne 802 FS), OSCMix-Fork `huddx01/oscmix` (`device_ff802.c`,
`oscmix.c`), snd-firewire-ctl-services (`protocols/fireface/src/latter.rs`,
`latter/ff802.rs`). Die beiden Programmquellen benutzen verschiedene
Transporte (USB-MIDI bzw. FireWire) und kommen auf dieselben Register.

| Funktion | Eingänge | Bedienung | Register | Status |
|---|---|---|---|---|
| **Inst** (TS-Klinke statt XLR) | nur 9–12 | **nur Software** (TotalMix; kein Taster am Gerät) | `(i−1)<<8 \| 0x09`, Wert 0/1 | [P] beide Quellen; Handbuch S. 57 |
| 48 V Phantomspeisung | nur 9–12 | nur Software | `(i−1)<<8 \| 0x08`, Wert 0/1 | [P]; **wird nie geschrieben** |
| Gain 9–12 | nur 9–12 | **Regler am Gerät** (+6 … +60 dB XLR) | keines bekannt | [P] in keiner Quelle ein Register; Handbuch S. 48: Bedienung am Gerät „limited to the direct access on Gains and Volume“ |
| Gain 1–8 (digital) | nur 1–8 | Software | `(i−1)<<8 \| 0x07`, 0…120 = 0…12 dB | [P]; nicht Teil dieses Auftrags |
| Referenzpegel 1–8 | nur 1–8 | Software | `(i−1)<<8 \| 0x08` | [P]; nicht Teil |
| Pad, AutoSet | – | – | für das 802 nicht vorhanden | [P] |

Handbuch, wörtlich:

- S. 57: „**Inst.** Switches inputs 9 to 12 individually from XLR to the
  TS jack.“ und „the option Inst exists only in input channels 9-12“.
- S. 9: Die Combo-Buchsen haben LEDs für „Signal (SIG), Phantom power
  (48V) and activated TS input. The latter is high impedance and can be
  used as instrument input as well.“
- S. 40: „The gain range of the XLR inputs is 54 dB, adjustable from
  +6 dB to +60 dB.“

FireWire-Projekt (`latter.rs`): Inst wird als `mic_insts[i] as i16`
(0/1) gesendet; „When enabling the setting for instrument, the setting
for phantom powering is disabled automatically“ – solange Inst an ist,
sendet es 48 V = 0. OSCMix sendet boolesche Werte als 0/1 (`setbool`).

**Persistenz [N]:** Das Gerät behält Inst bei USB-Neuverbindung, beim
Wechsel proprietär ↔ CC und nach vollständiger Stromunterbrechung
(Hardwaretest 2026-12-04, alle vier Eingänge). Auch der Mixerzustand
bleibt erhalten (die alte Querverbindung Playback 3/4 → Phones 11/12
überdauerte Aus/Ein, [mixer_v4.md](mixer_v4.md)). Die
Mixer-Initialisierung setzt Inst deshalb nicht; es genügt, Inst einmal zu
setzen.

### 2.2 Ursache der Pegelunterschiede

**[N], im Hardwaretest bestätigt (2026-12-04):** Ohne Inst ist ein Front-Eingang auf die
XLR-Buchse geschaltet; ein Klinkenstecker in der TS-Buchse ist dann nicht
die Quelle des Eingangs. Das passt zu allen Beobachtungen:

- Input 9 (INST an): Bass in der TS-Buchse ist die Quelle → normaler Pegel,
  Gain wirkt, hörbar.
- Input 10 (INST aus): Der Eingang hört auf die leere XLR-Buchse → der
  Gain-Regler verstärkt nur deren Rauschen; der Bass erscheint höchstens
  als Übersprechen (−75 dBFS) → „Gain ohne Wirkung“, nicht hörbar.
- Input 11/12: gleiches Bild (−91/−76 dBFS); nicht hörbar, außerdem
  fehlte das Routing im Mixer (v4 leitet nur Input 9 auf die Ausgänge).

Mit dem CC-Modus hat das nichts zu tun: Inst ist auch im
proprietären Modus nur per TotalMix schaltbar. Nachweis: Mit Inst an
leuchtet die INST-LED, Input 10–12 liefern −26,9 / −21,2 / −21,5 dBFS RMS
statt −75 … −91 dBFS, und der Gain-Regler wirkt (Abschnitt 4).

### 2.3 Rücklesen

[N] Das Gerät meldet von sich aus nur `0x3F00` (Phase 2a, 3300 Wörter in
Ruhe); Drehen eines Reglers erzeugte keine Meldung. Eine
Refresh-Anforderung (`0x3F99 = 0x0812`, nur OSCMix) ist ungeprüft und wird
nicht gesendet. **Kein Zustand der Eingangsstufe ist auslesbar.**
`ff802-input` zeigt deshalb nur, was es sendet; den echten Zustand zeigt
die INST-LED. Es wird nichts gespeichert.

## 3. Umsetzung

### 3.1 Direct Monitoring: Mixer-Konfiguration v5 (204 Register)

| Nr. | Inhalt | Wert |
|---|---|---|
| 1–168 | v4 unverändert (Playback-Matrix 12×12, Ausgangspegel, Input 9 → 1–12) | wie bisher |
| 169–180 | Input 10 → Ausgang 1–12 | `0x2666` (30 %) |
| 181–192 | Input 11 → Ausgang 1–12 | `0x2666` |
| 193–204 | Input 12 → Ausgang 1–12 | `0x2666` |

- Adresse: `0x4000 | (o−1)<<6 | (i−1)`, Quellindex 9–11 für Input 10–12.
  Die Formel ist für Input 9 (Index 8) auf allen zwölf Ausgängen am Gerät
  bestätigt; für Input 10–12 (Index 9–11) im Hardwaretest vom 2026-12-04
  ebenfalls [N] (Direct Monitoring aller vier Eingänge gehört).
- Prüfsummen: v5 `0xCB67AE61`, v4 `0xC43D2879`, v3 `0xEC858A44`,
  v2 `0xC97A359C`; alle vier werden vor jedem Lauf geprüft. Ein Abbruch
  nach Nachricht 168 hinterlässt genau v4.
- Übertragung: ein Durchgang ≈ 2,1 s (204 × 10 ms), Dienst zweimal mit
  5 s Pause ≈ 9,3 s; im ungünstigsten Fall (Sperre ≈ 20 s, MIDI-Port
  ≤ 15 s) ≈ 45 s, unter `TimeoutStartSec=60`.
- Nicht geändert: Line 1–8, Inst, 48 V, Gain, Playback/Ausgänge 13–30.

**Summierung und Übersteuerung (berechnet, nicht gemessen):** Auf jedem
Ausgang addieren sich Playback (0 dB) und die vier Eingänge mit je 0,3.
Nachgewiesen ist nur der Betrieb mit **einem** Eingang zur Zeit (ein
Instrument); gleichzeitig genutzte Eingänge und Musik dazu wurden nicht
getestet. Rechnerische Summen:

| Situation | Summe (linear) | Pegel |
|---|---|---|
| ein Eingang bei 0 dBFS | 0,3 | −10,5 dBFS |
| vier Eingänge gleichzeitig bei 0 dBFS, gleichphasig | 1,2 | **+1,6 dBFS** |
| vier Eingänge bei −6 dBFS Spitze | 0,6 | −4,4 dBFS |
| dazu Playback bei 0 dBFS | +1,0 | bis +6,8 dBFS |

Ob der DSP-Mixer intern Reserve hat oder bei 0 dBFS begrenzt, ist nicht
bekannt [O]; die interne Reserve (Headroom) ist nicht untersucht.
Die getesteten Pegel (30 %) bleiben unverändert. Praktisch: Bei mehreren gleichzeitig benutzten Eingängen die
Gains so einstellen, dass die Spitzen unter etwa −6 dBFS bleiben
(SIG-LED grün, CLIP-LED aus), und die Wiedergabe leiser. In der Messung
vom 2026-12-03 erreichte Input 9 0,0 dBFS (übersteuert). Rückkopplung:
Die Eingänge liegen auch auf Analog 1–8 (Lautsprecher).

### 3.2 Eingangsstufe: `ff802-input`

```
ff802-input --list                          was einstellbar ist; kein Gerätezugriff
ff802-input --inst <9..12> on|off           Probelauf: Gerät, Karte, MIDI-Port; sendet nichts
ff802-input --inst <9..12> on|off --apply   sendet genau diesen einen Wert (ohne Rückfrage)
ff802-input --inst 10 on --apply --connection <kernel name>   bei mehreren Geräten
ff802-input --help | --version

ff802-cc-auto input list
ff802-cc-auto input inst <9..12> on|off [apply]   dasselbe über ff802-cc-auto
```

- Ein Aufruf = ein Registerwert (`0x0809`, `0x0909`, `0x0A09`, `0x0B09`,
  Wert 0/1). Gleiche Geräteauswahl, Sperre, Port- und Verbindungsprüfung
  wie `ff802-mixer-init`; Schreiben nur im Paketbau
  (`FF802_ENABLE_MIXER_WRITE`).
- **Keine Bestätigungsabfrage (seit 0.3.0):** `--apply` ist die Freigabe;
  es braucht kein Terminal und liest keine Eingabe. Ohne `--apply` nur
  Probelauf.
- `--48v`/`--phantom` und `--gain` werden mit Erklärung abgelehnt
  (Exit 2). Der Sendeweg (`ff802_mixer_run`) nimmt eine fremde Liste nur
  an, wenn **jeder** Eintrag ein erlaubter Inst-Wert oder ein Eintrag der
  geprüften Rollback-Liste ist; 48 V (`..08`), Gain und andere
  Mixerregister werden dort abgelehnt.
- Exit: 0 gesendet bzw. Probelauf, 2 Aufruf, 3 nichts gesendet (kein Gerät,
  kein Port, Prüfung, Schreiben nicht einkompiliert), 4 Senden
  fehlgeschlagen. Exit 3 für „Bestätigung abgelehnt“ gibt es nicht mehr.
- Was das Gerät daraus macht, zeigt nur die INST-LED.

### 3.3 Vier Regelungen eines Front-Eingangs

| Regelung | Wo | wirkt auf | Software |
|---|---|---|---|
| **Gain** | Regler am Gerät (+6 … +60 dB) | analoger Pegel vor dem Wandler: Aufnahme **und** Direct Monitoring | keine (kein Register bekannt) |
| **Inst** | `ff802-input` | welche Buchse die Quelle ist (TS-Klinke oder XLR); INST-LED | `ff802-input --apply` |
| **Aufnahmepegel** | Quelle „Analog Input 9…12“ in Plasma/PipeWire | nur das aufgenommene Signal (Software-Lautstärke) | PipeWire |
| **Direct Monitoring** | interner Mixer: Input → Ausgänge mit 30 %, danach Ausgangspegel und Kopfhörerregler am Gerät | nur das Gehörte, latenzfrei; nicht die Aufnahme | Mixer-Initialisierung (fest) |

Direct Monitoring läuft vollständig im Gerät. Das Signal erscheint deshalb
nicht in den Pegelanzeigen von KDE/PipeWire (die zeigen nur, was die
Programme abspielen), und die Lautstärke eines Ausgangs in KDE ändert es
nicht. Das ist der Signalweg der Hardware, kein Fehler; eine Anzeige oder
ein Software-Monitoring ist bewusst nicht vorgesehen.

### 3.4 Automatische Tests

| Test | Inhalt |
|---|---|
| `test_mixer_init` | 204 Einträge gegen Literale (die 36 neuen in der Shell berechnet), v5/v4/v3/v2-Prüfsummen, Input 9–12 je genau einmal auf jedem Ausgang mit `0x2666`, mono, keine Inst/48-V-Register; Rollback-Liste: genau die 36 v5-Adressen mit `0x0000`, Prüfsumme `0xCDDC2EE5` aus Literalen |
| `test_input_ctl` | Adressen; über alle 65 536 Adressen genau 4 erlaubte Register (je Wert 0/1), 48 V nie, Werte ≥ 2 nie |
| `test_mixer_run` | 204 Nachrichten, Abbrüche bei 168/169/204, zwei Durchgänge (408), Fehler im 2. Durchgang; fremde Liste: Inst und die Rollback-Liste gesendet, 48 V/Wert 2/Mixerregister/Input 9 aus/gemischte/leere Liste abgelehnt, ohne das Sequencer-Gerät zu öffnen |
| `input_tool` | `ff802-input` (Simulation): alle 8 Inst-Werte byte-genau (unabhängiger Encoder), Probelauf, `--apply` **ohne Terminal** und mit beliebiger Eingabe: genau ein Wert, abgelehnte Optionen, Geräteauswahl, Fehler |
| `mixer_init_tool` | `ff802-mixer-init`: 204 Nachrichten byte-genau, `--apply` ohne Terminal, `--rollback-v5` (Liste, Probelauf, 36 Nachrichten genau einmal, keine zweite Runde) |
| `cc_tool` | `ff802-cc` (Simulation, ohne Terminal): `enable` und `disable` je genau eine Übertragung ohne Rückfrage, Port-Reset; alle Vorbedingungen (Port nicht schreibbar, kein/zwei Geräte, Automatik an, Audio läuft, falscher Treiber, Kerneltreiber) und die letzte Prüfung verhindern das Senden; keine Wiederholung bei Fehlern |
| `auto_flow`, `auto_switch`, `auto_control`, `auto_notify` | Dienst und Wrapper; Prüfskript `ff802-inputs-check.sh post` und `udev` gegen einen simulierten Dienstlauf |
| `deb_*_package` | Pakete 0.6.0 / 0.3.0 / 0.4.0, Inhalt, Installation, Upgrade, Reproduzierbarkeit |
| `inputs_hwtest_script`, `check_mixer_sources` | Host-Aufnahmeskript; Quellregeln für Register und 48 V |

## 4. Hardwaretest der Entwicklungsstände (2026-12-03/04, Anwender)

Pakete `ff802-cc` 0.5.0, `ff802-cc-auto` 0.3.0~dev1, `ff802-ucm-profile`
0.4.0~dev1. Messprotokolle: [hw_results/ff802-inputs-hwtest-20261204.txt](hw_results/ff802-inputs-hwtest-20261204.txt),
[hw_results/ff802-t3-verify-20261204.txt](hw_results/ff802-t3-verify-20261204.txt);
Rohdaten mit Manifest im lokalen Archiv `build-archive-inputs-20261204/`
(nicht im Repository).

**Bestanden:**

- Vier Mono-Eingänge „Analog Input 9…12“ im HiFi-Profil, Zuordnung
  AUX8…AUX11; `ff802-t3-host.sh verify` bestanden; sechs Stereoausgänge,
  Lautstärken und Standardausgang unverändert.
- Direct Monitoring aller vier Eingänge (Kopfhörer).
- Inst per Software für alle vier Eingänge an; für Input 9 und 12 aus und
  wieder an (INST-LED).
- Inst bleibt bei USB-Neuverbindung, beim Wechsel proprietär ↔ CC und nach
  vollständiger Stromunterbrechung (alle vier).
- Gain-Regler aller vier Eingänge wirken.
- Manuelle Umschaltung in beide Richtungen (`ff802-cc` 0.5.0, mit
  Bestätigung) und automatische CC-Umschaltung mit Port-Reset.
- Mixer-Initialisierung v5 nach USB-Neuverbindung, Software-Moduswechsel
  und Stromunterbrechung: zweimal 204 Register, `0xCB67AE61`, Basis v4
  `0xC43D2879`, Playback-Matrix 12/132 unverändert, kein Inst- oder
  48-V-Register geschrieben (`ff802-inputs-check.sh post`).
- PipeWire/UCM-Regression: sechs Ausgänge, vier Eingänge; Musik gehört über
  Analog 3/4, Kopfhörer 9/10 und 11/12.

**Aufnahme** (Bass, alle vier Quellen gleichzeitig aufgenommen, RMS):

| Eingang | Pegel der Quelle | Abstand zu den übrigen Quellen |
|---|---:|---:|
| Input 9 | −25,9 dBFS (2026-12-03) | – |
| Input 10 | −26,9 dBFS | ≥ 62,4 dB |
| Input 11 | −21,2 dBFS | ≥ 65,1 dB |
| Input 12 | −21,5 dBFS | ≥ 64,8 dB |

Gain Input 10: Mitte −26,9, Minimum −47,0 dBFS RMS (−20,1 dB). Von Hand
gespielt, keine kalibrierte Messung; weitere Messungen bei minimalem Gain
auf Wunsch des Anwenders nicht durchgeführt.

**Grenzen:** ein Gerät, ein Instrument, ein Eingang zur Zeit (Summierung
nicht geprüft); Analog 1/2, 5/6, 7/8 diesmal nur softwareseitig geprüft;
Pegel gehört bzw. digital gemessen, nicht analog. Die Abfragen-freien
Befehle und `--rollback-v5` von 0.6.0 hat erst die Abnahme des
Release-Kandidaten geprüft (Abschnitt 5).

## 5. Abschließende Host-Prüfung des Release-Kandidaten v0.6.0 RC1

**Bestanden am 2026-12-04** (Anwender) mit `build-release-v0.6.0-rc1/`
(Commit `bd41d62`). Protokolle:
[hw_results/ff802-rc1-hwtest-20261204.txt](hw_results/ff802-rc1-hwtest-20261204.txt),
[hw_results/ff802-t3-verify-rc1-20261204.txt](hw_results/ff802-t3-verify-rc1-20261204.txt);
Rohdaten im lokalen Archiv `build-archive-rc1-20261204/`.

- Prüfsummen der drei RC1-Pakete und der drei Pakete von v0.5.0 (Rückweg)
  bestanden; Installation erfolgreich; Automatik- und Mixer-Einstellungen
  blieben erhalten.
- Nach Aus- und Einschalten bei bestehender USB-Verbindung: automatische
  CC-Umschaltung, Port-Reset, Wiedererkennung, Mixer-Initialisierung v5
  zweimal mit 204 Registern (`0xCB67AE61`, Basis v4 `0xC43D2879`); kein
  Inst- oder 48-V-Register geschrieben. Die einmal ausgebliebene
  Initialisierung (Abschnitt 7) trat nicht wieder auf.
- Manuell: Automatik aus; `sudo ff802-cc disable < /dev/null` bei
  laufender Wiedergabe **verweigert, nichts übertragen**; nach Ende der
  Wiedergabe CC-Deaktivierung erfolgreich; `sudo ff802-cc enable <
  /dev/null` mit Port-Reset erfolgreich; Automatik wieder an. Keine
  Rückfrage, kein Umstecken nötig.
- `ff802-input --inst 12 off --apply < /dev/null` und `… on --apply`: je
  genau ein Wert auf `0x0B09`, keine Rückfrage; die INST-LED leuchtete nach
  `on`. Das Erlöschen bei `off` wurde in diesem Lauf nicht ausdrücklich
  bestätigt (im Entwicklungstest schon, Abschnitt 4). Ein erster Versuch
  unter dem getrennten Administratorkonto scheiterte wie erwartet am
  fehlenden Zugriff auf `/dev/snd/seq`; dabei wurde nichts übertragen.
  Die Zugriffsrechte bleiben unverändert: `ff802-input` und
  `ff802-mixer-init` laufen als angemeldeter Desktop-Benutzer.
- `ff802-mixer-init --apply < /dev/null`: 204/204, ein Durchgang, keine
  Rückfrage, keine Fehler.
- `--rollback-v5 --dry-run`: genau 36 Register (Input 10–12 →
  Ausgänge), alle `0x0000`, Prüfsumme `0xCDDC2EE5`, nichts gesendet;
  `--apply`: 36/36, Bass an Input 10 danach nicht mehr im Kopfhörer. Die
  übrigen 35 Routings nur über Registerliste und Übertragung geprüft.
- `ff802-cc-auto mixer-init apply < /dev/null`: 204/204, Bass an Input 10
  wieder zu hören.
- Aufnahme (`ff802-inputs-hwtest.sh record 10 6`): Input 10 −39,1 dBFS
  RMS, Input 9 −86,5 (47,4 dB Abstand), Input 11 −99,1 (60,0 dB), Input 12
  −100,5 (61,4 dB); „passed“.
- `ff802-t3-host.sh verify`: PASSED (2026-12-04T10:30:18Z), Profil 0.4.0,
  sechs Stereoausgänge (AUX0…AUX11) und vier Mono-Eingänge (AUX8…AUX11)
  wie vorgesehen. Lautstärken und Standardausgang (zum Testzeitpunkt
  Analog Output 3/4) sind Benutzereinstellungen.
- `ff802-cc-auto status` / `mixer-init status`: Automatik und
  Initialisierung an, CC-Modus, nichts ausstehend, keine Reset-Sperre,
  letzte Initialisierung `done`, v5 204/204 zweimal, Basis v4 168
  `0xC43D2879`; alle Komponenten vorhanden. Die Statusbeschreibung der
  Initialisierung war dabei noch die von v2; sie ist für das finale
  Release korrigiert (nur Text).

Der Prüfplan, wie er ausgeführt wurde:

Pakete in `build-release-v0.6.0-rc1/`, Rückweg `build-release-v0.5.0-rc2/`.
Lautsprecher leise, Kopfhörer leise, an den XLR-Buchsen 9–12 nichts.
`sudo`-Befehle als `admin`, alle anderen als `bernhard` in der
Plasma-Sitzung, im Projektordner. Zu prüfen ist vor allem, was die
Entwicklungsstände noch nicht hatten.

| # | Prüfung | Befehl / Handlung | erwartet |
|---|---|---|---|
| 1 | Prüfsummen, Installation | `tools/hw-test/ff802-inputs-check.sh pre build-release-v0.6.0-rc1 build-release-v0.5.0-rc2`; `sudo dpkg -i build-release-v0.6.0-rc1/*.deb`; `ff802-cc --version` | „all checks passed“; `ff802-cc 0.6.0 (git <Revision von HEAD>, …)` |
| 2 | Automatik und Mixer v5 | Fireface aus, ein; `tools/hw-test/ff802-inputs-check.sh post "10 min ago"` | „all checks passed“ |
| 3 | `disable` ohne Rückfrage | `ff802-cc-auto off`; `sudo ff802-cc disable < /dev/null` | kein Prompt, Exit 0, Gerät `2a39:3fcd` |
| 4 | `enable` ohne Rückfrage | `sudo ff802-cc enable < /dev/null` | kein Prompt, Port-Reset, Exit 0, Gerät `0424:3fdd`; danach `ff802-cc-auto on` |
| 5 | `ff802-input` ohne Rückfrage | `ff802-input --inst 12 off` (Probelauf), `ff802-input --inst 12 off --apply < /dev/null`, dann `… on --apply` | Probelauf sendet nichts; INST-LED 12 aus, dann an |
| 6 | Handlauf ohne Rückfrage | `ff802-mixer-init --apply < /dev/null` | 204 Nachrichten einmal, Exit 0 |
| 7 | Rollback-Probelauf | `ff802-mixer-init --rollback-v5 --list`, `--dry-run` | 36 Werte, Prüfsumme `0xCDDC2EE5`; nichts gesendet |
| 8 | Rollback (optional) | `ff802-mixer-init --rollback-v5 --apply`, Bass an Input 10: nicht mehr im Kopfhörer; danach `ff802-cc-auto mixer-init apply`: wieder hörbar | Input 10–12 aus bzw. wieder an; Input 9 unverändert hörbar |
| 9 | Aufnahme und Übersprechen | `tools/hw-test/ff802-inputs-hwtest.sh record n` für einen oder mehrere Eingänge | „passed“ |
| 10 | Regression | `FF802_T3_OUT=$PWD/build-t3-rc1 bash tools/hw-test/ff802-t3-host.sh verify`; Musik auf den Ausgängen | „verify PASSED“, Lautstärken und Standardausgang unverändert |

## 6. Rückweg (v0.6.0 → v0.5.0)

Was ein Paket-Downgrade am Gerät **nicht** ändert: Der Fireface behält
seinen Mixerzustand und Inst. `ff802-cc-auto` 0.2.1 (v4) schreibt die 36
Routings Input 10–12 → Ausgänge nicht; sie blieben nach einem bloßen
Downgrade auf 30 %, und Inst bliebe gesetzt. Ein Aus- und Einschalten setzt
den Mixer nicht zurück (nachgewiesen).

Gezieltes Rollback, **vor** dem Downgrade, mit angeschlossenem Gerät im
CC-Modus und noch installiertem 0.3.0:

```sh
ff802-mixer-init --rollback-v5 --list      # die 36 Werte, kein Gerätezugriff
ff802-mixer-init --rollback-v5 --dry-run   # Gerät, Karte, MIDI-Port; sendet nichts
ff802-mixer-init --rollback-v5 --apply     # Input 10–12 → Ausgang 1–12 = 0x0000, einmal
ff802-input --inst 10 off --apply          # nur falls Inst zurück soll (je Eingang)
sudo apt install --allow-downgrades ./ff802-cc_0.5.0_amd64.deb \
    ./ff802-cc-auto_0.2.1_amd64.deb ./ff802-ucm-profile_0.3.1_all.deb
```

- Die Rollback-Liste enthält genau die 36 Adressen der v5-Einträge
  169–204 mit dem am Gerät belegten Aus-Wert `0x0000` (Prüfsumme
  `0xCDDC2EE5`), nichts anderes: nicht Input 9, nicht die Playback-Matrix,
  nicht Inst oder 48 V. Sie wird vor dem Senden gegen die v5-Tabelle
  geprüft; der Sendeweg lehnt jede abweichende Liste ab.
- Ist die automatische Initialisierung an und wird das Gerät zwischen
  Rollback und Downgrade neu verbunden, setzt v5 die Routings wieder; dann
  das Rollback wiederholen. Nach dem Downgrade setzt v4 bei der nächsten
  Verbindung seine 168 Werte; Input 10–12 bleiben aus.
- Input 9 auf allen Ausgängen (30 %) und die Playback-Matrix bleiben wie in
  v4. Nur `ff802-ucm-profile` 0.3.1 zurück: „Analog Input 1/2“ statt der
  vier Mono-Quellen (Fireface danach einmal neu verbinden).
- Das Rollback ist automatisch getestet und am Gerät mit RC1 exemplarisch
  bestätigt (Input 10, Abschnitt 5).
- Das Rollback stellt **keinen** früheren Mixerzustand des Geräts wieder
  her: Es schaltet genau die 36 von v5 hinzugefügten Routings aus. Was
  vor v5 auf diesen Registern stand (etwa aus TotalMix FX), ist nicht
  bekannt und wird nicht zurückgeholt; Inst, Gain und 48 V bleiben, wie sie
  sind.

## 7. Fehlersuche: einmalig ausgebliebene Initialisierung

**Befund (Anwender, 2026-12-04):** Direkt nach der Installation von
0.3.0~dev1 lief nach dem Aus- und Einschalten keine Initialisierung
(keine Meldung im Journal). Gerät im CC-Modus erkannt; beide Units und die
udev-Regel vorhanden; das USB-Gerät hatte das Tag `systemd`, aber keine
Eigenschaft `SYSTEMD_WANTS`. Nach physischem Neuverbinden lief sie
vollständig, ebenso danach beim Software-Moduswechsel mit Port-Reset und
nach einer Stromunterbrechung.

**Geprüft (Code und Paket):**

- Die udev-Regel `70-ff802-cc-auto.rules` ist zwischen 0.2.1 und
  0.3.0~dev1 byte-gleich; `SYSTEMD_WANTS` wird nur bei `ACTION=="add"`
  gesetzt.
- `postinst` führt `systemctl daemon-reload` und
  `udevadm control --reload-rules` aus; `prerm`/`postrm` tun beim Upgrade
  nichts. Es gibt bewusst kein `udevadm trigger` (die Installation soll
  kein Gerät ansprechen).
- dpkg ersetzt die Regeldatei atomar; ein Zeitfenster ohne Regel gibt es
  dabei nicht.

**Mögliche Ursachen (nicht belegt):** Das Ereignis des Wiedereinschaltens
wurde nicht als `add` verarbeitet oder fiel in den Neuladevorgang der
Regeln; ein von udev nachgeladener Gerätezustand ohne die Eigenschaft des
`add`-Ereignisses; systemd hat die Geräte-Unit nicht als neu angesehen.
Ohne das Journal dieses Zeitpunkts lässt sich keine davon nachweisen.

**Ergebnis:** nicht reproduziertes Einzelereignis mit ungeklärter Ursache;
keine Code-Änderung. Abhilfe: USB-Kabel neu stecken oder
`ff802-cc-auto mixer-init apply`. Tritt es erneut auf, sofort und vor dem
Neuverbinden (nur lesend):

```sh
tools/hw-test/ff802-inputs-check.sh udev   # udev-Eigenschaften, Regel, Units, Journal
udevadm monitor --udev --property           # in einem zweiten Terminal beim nächsten Aus/Ein
```
