# Front-Eingänge 9–12: Eingangsstufe, Direct Monitoring, Hardwaretest

> **Stand 2026-12-03:** umgesetzt und automatisch getestet, am Gerät noch
> nicht geprüft. Entwicklungspakete `ff802-cc-auto` 0.3.0~dev1 (Mixer v5,
> `ff802-input`) und `ff802-ucm-profile` 0.4.0~dev1 (vier Mono-Quellen,
> [audio_inputs.md](audio_inputs.md)). Betrifft nur das **ursprüngliche**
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

**Nicht im Gerät steuerbar:** Ob das Gerät Inst über das Aus- und
Einschalten behält, steht in keiner Quelle [O]. Der Mixerzustand bleibt
nachweislich erhalten (die alte Querverbindung Playback 3/4 → Phones 11/12
überdauerte Aus/Ein, [mixer_v4.md](mixer_v4.md)) [N]; für Inst wird es im
Hardwaretest geprüft.

### 2.2 Ursache der Pegelunterschiede

**[P], stark gestützt:** Ohne Inst ist ein Front-Eingang auf die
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
proprietären Modus nur per TotalMix schaltbar. Nachweis im Hardwaretest:
Inst an → INST-LED an, Pegel steigt deutlich, Gain wirkt.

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
  bestätigt [N]; die Reihenfolge der Quellen (8 Line, dann 4 Mic) nennen
  beide Quellen [P]. Für 10–12 steht der Hardwaretest aus.
- Prüfsummen: v5 `0xCB67AE61`, v4 `0xC43D2879`, v3 `0xEC858A44`,
  v2 `0xC97A359C`; alle vier werden vor jedem Lauf geprüft. Ein Abbruch
  nach Nachricht 168 hinterlässt genau v4.
- Übertragung: ein Durchgang ≈ 2,1 s (204 × 10 ms), Dienst zweimal mit
  5 s Pause ≈ 9,3 s; im ungünstigsten Fall (Sperre ≈ 20 s, MIDI-Port
  ≤ 15 s) ≈ 45 s, unter `TimeoutStartSec=60`.
- Nicht geändert: Line 1–8, Inst, 48 V, Gain, Playback/Ausgänge 13–30.

**Summierung und Übersteuerung [P], nicht gemessen:** Auf jedem Ausgang
addieren sich Playback (0 dB) und die vier Eingänge mit je 0,3:

| Situation | Summe (linear) | Pegel |
|---|---|---|
| ein Eingang bei 0 dBFS | 0,3 | −10,5 dBFS |
| vier Eingänge gleichzeitig bei 0 dBFS, gleichphasig | 1,2 | **+1,6 dBFS** |
| vier Eingänge bei −6 dBFS Spitze | 0,6 | −4,4 dBFS |
| dazu Playback bei 0 dBFS | +1,0 | bis +6,8 dBFS |

Ob der DSP-Mixer intern Reserve hat oder bei 0 dBFS begrenzt, ist nicht
bekannt [O]. Praktisch: Bei mehreren gleichzeitig benutzten Eingängen die
Gains so einstellen, dass die Spitzen unter etwa −6 dBFS bleiben
(SIG-LED grün, CLIP-LED aus), und die Wiedergabe leiser. In der Messung
vom 2026-12-03 erreichte Input 9 0,0 dBFS (übersteuert). Rückkopplung:
Die Eingänge liegen auch auf Analog 1–8 (Lautsprecher).

### 3.2 Eingangsstufe: `ff802-input`

```
ff802-input --list                          was einstellbar ist; kein Gerätezugriff
ff802-input --inst <9..12> on|off           Probelauf: Gerät, Karte, MIDI-Port; sendet nichts
ff802-input --inst <9..12> on|off --apply   fragt nach SEND, sendet genau diesen einen Wert
ff802-input --inst 10 on --apply --connection <kernel name>   bei mehreren Geräten
ff802-input --help | --version

ff802-cc-auto input list
ff802-cc-auto input inst <9..12> on|off [apply]   dasselbe über ff802-cc-auto
```

- Ein Aufruf = ein Registerwert (`0x0809`, `0x0909`, `0x0A09`, `0x0B09`,
  Wert 0/1). Gleiche Geräteauswahl, Sperre, Port- und Verbindungsprüfung
  wie `ff802-mixer-init`; Schreiben nur im Paketbau
  (`FF802_ENABLE_MIXER_WRITE`).
- `--48v`/`--phantom` und `--gain` werden mit Erklärung abgelehnt
  (Exit 2). Der Sendeweg (`ff802_mixer_run`) nimmt eine fremde Liste nur
  an, wenn **jeder** Eintrag ein erlaubter Inst-Wert ist; 48 V
  (`..08`), Gain und Mixerregister werden dort ebenfalls abgelehnt.
- Exit: 0 gesendet bzw. Probelauf, 2 Aufruf, 3 nichts gesendet,
  4 Senden fehlgeschlagen.
- Was das Gerät daraus macht, zeigt nur die INST-LED. Die
  Mixer-Initialisierung setzt Inst nicht; bleibt Inst nach dem Aus- und
  Einschalten nicht erhalten, muss es nach jedem Einschalten neu gesetzt
  werden (dann wäre eine Option „bei jeder Verbindung setzen“ der nächste
  Schritt; sie ist bewusst noch nicht eingebaut, weil sie eine
  TotalMix-Einstellung überschreiben würde).

### 3.3 Automatische Tests

| Test | Inhalt |
|---|---|
| `test_mixer_init` | 204 Einträge gegen Literale (die 36 neuen in der Shell berechnet), v5/v4/v3/v2-Prüfsummen, Input 9–12 je genau einmal auf jedem Ausgang mit `0x2666`, mono, keine anderen Eingänge, keine Inst/48-V-Register, SysEx-Bytes aus Shell-Rechnung |
| `test_input_ctl` | Adressen; über alle 65 536 Adressen genau 4 erlaubte Register (je Wert 0/1), 48 V nie, Werte ≥ 2 nie; Einträge, Bezeichnungen, SysEx |
| `test_mixer_run` | 204 Nachrichten, Abbrüche bei 168/169/204, zwei Durchgänge (408), Fehler im 2. Durchgang bei 211/408; fremde Liste: Inst gesendet, 48 V/Wert 2/Mixerregister/gemischte Liste/leere Liste abgelehnt, ohne das Sequencer-Gerät zu öffnen |
| `input_tool` | `ff802-input` (Simulation): Liste, alle 8 Inst-Werte byte-genau (unabhängiger Encoder), Probelauf, Bestätigung, abgelehnte Optionen (48 V, Gain, falsche Eingänge), Geräteauswahl, Fehler; echtes Programm: nur Sequencer-Funktionen |
| `mixer_init_tool`, `auto_flow`, `auto_switch`, `auto_control`, `auto_notify` | Dienst und Handlauf mit 204 Werten byte-genau, Journal, `mixer-result` (Basis v4), Wrapper `ff802-cc-auto input`; Prüfskript `ff802-inputs-check.sh post` gegen einen simulierten Dienstlauf (und zwei Gegenproben) |
| `deb_auto_package` | `ff802-input` im Paket, gleiche Schreibfunktionen, nie ausgeführt; Tabelle aus den Formeln als Bytes in Dienst und `ff802-mixer-init` |
| `inputs_hwtest_script` | Host-Aufnahmeskript mit nachgebildetem `pactl`/`pw-record`: Quellen, gleichzeitige Aufnahme, Übersprech-Urteil |
| `check_mixer_sources` | 48-V-Kennung und Adressberechnung der Eingangsstufe nur im Eingangsmodul |

## 4. Hardwaretest (Kubuntu-Office)

**Vorbereitung:** Lautsprecher aus oder leise, Kopfhörer leise. Ein
Instrument (Bass) mit Klinkenkabel. An den XLR-Buchsen 9–12 nichts
anschließen. Befehle mit `sudo` als `admin`, alle anderen als `bernhard`
in der Plasma-Sitzung, im Projektordner
`/home/bernhard/Develop/fireface802-cc`.

Pakete: `build-deb-inputs-dev1/` (neu), `build-release-v0.5.0-rc2/`
(Rückweg). `ff802-ucm-profile` 0.4.0~dev1 ist bereits installiert.

| # | Prüfung | Befehl / Handlung | erwartet |
|---|---|---|---|
| 1 | Prüfsummen, Installation | `tools/hw-test/ff802-inputs-check.sh pre build-deb-inputs-dev1 build-release-v0.5.0-rc2`, dann `sudo dpkg -i build-deb-inputs-dev1/ff802-cc-auto_0.3.0~dev1_amd64.deb` (und, falls nicht installiert, `…/ff802-ucm-profile_0.4.0~dev1_all.deb`); `ff802-mixer-init --list \| head -3`; `ff802-input --list` | „all checks passed“; v5, 204, `0xCB67AE61`; Inst-Register 0x0809…0x0B09 |
| 2 | CC-Umschaltung | Fireface aus, 10 s, ein; 20 s warten | Benachrichtigung „Class-Compliant-Modus aktiv“ |
| 3 | Mixer-Initialisierung | `tools/hw-test/ff802-inputs-check.sh post "10 min ago"` | „all checks passed“ (204 × 2, Input 9–12 je 12, Matrix 12/132) |
| 4 | Inst / INST-LEDs | je Eingang n = 10, 11, 12: `ff802-input --inst n on` (Probelauf), dann `ff802-input --inst n on --apply`, `SEND`; danach `--inst 10 off --apply` und wieder `on` | INST-LED von n geht an; bei `off` aus, bei `on` wieder an; 9 bleibt an; 48-V-LEDs bleiben aus |
| 5 | Direct Monitoring | Bass nacheinander an 9, 10, 11, 12 (TS-Buchse), spielen | jeweils auf Phones 9/10 (und 11/12, Analog) hörbar, ähnlich laut bei ähnlichem Gain |
| 6 | Gain | je Eingang: `tools/hw-test/ff802-inputs-hwtest.sh record n 6` einmal mit Gain in der Mitte, einmal mit Gain auf Minimum (gleich stark spielen) | RMS der Quelle n sinkt deutlich (≥ 10 dB); SIG-LED reagiert |
| 7 | Aufnahme aller vier Quellen | `tools/hw-test/ff802-inputs-hwtest.sh record n` für n = 9…12, Bass jeweils an n | „passed“, deutlicher Pegel auf Analog Input n |
| 8 | Übersprechen | in 7 enthalten | jede andere Quelle ≥ 20 dB leiser |
| 9 | Wiedergabe-Regression | `FF802_T3_OUT=$PWD/build-t3-inputs2 bash tools/hw-test/ff802-t3-host.sh verify`; Musik nacheinander auf allen sechs Ausgängen | „verify PASSED“; jedes Paar nur auf seinem Ausgang, Lautstärken unverändert |
| 10a | USB neu verbinden | Kabel ab, an; `ff802-inputs-check.sh post "5 min ago"`; INST-LEDs ansehen; 7 für einen Eingang | bestanden; INST-LEDs wie vorher |
| 10b | Aus- und Einschalten | Gerät aus, ein; wie 10a | bestanden; **INST-LEDs: notieren, ob 10–12 an bleiben** (Persistenz von Inst) |
| 11 | Rückweg (nur bei Bedarf) | siehe unten | Stand vor diesem Test |

Ergebnisse bitte mit den Ausgaben der Skripte und den Ordnernamen
`build-diag-inputs/hwtest-…` zurückmelden; die Rohdaten bleiben dort.

## 5. Rückweg

Auf den veröffentlichten Stand v0.5.0 (Mixer v4, „Analog Input 1/2“):

```sh
sudo sh -c 'cd /home/bernhard/Develop/fireface802-cc/build-release-v0.5.0-rc2 && sha256sum -c SHA256SUMS &&
  dpkg -i ff802-cc-auto_0.2.1_amd64.deb ff802-ucm-profile_0.3.1_all.deb'
```

Nur Mixer v4 und ohne `ff802-input`, die vier Mono-Quellen behalten:
nur `ff802-cc-auto_0.2.1_amd64.deb` installieren. Danach das Fireface
einmal aus- und wieder einschalten.

Was danach im Gerät bleibt: Die 36 Routings Input 10–12 → Ausgänge
bleiben auf 30 % (v4 schreibt sie nicht) und mit `ff802-input` gesetztes
Inst bleibt, wie das Gerät es hält. Zurücksetzen bei Bedarf:
`ff802-input --inst n off --apply` vor dem Rückweg; die Routings nur mit
TotalMix FX oder OSCMix.
