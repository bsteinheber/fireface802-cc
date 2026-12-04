# Eingänge im HiFi-Profil: Analog Input 9–12 (mono)

> **Stand 2026-12-04: am Gerät getestet** mit `ff802-ucm-profile`
> 0.4.0~dev1; unverändert im Release-Paket 0.4.0 (v0.6.0): `verify PASSED`, vier Mono-Quellen,
> Zuordnung durch Aufnahmen bestätigt (Anwender). Betrifft nur das
> UCM-Profil. Die unterschiedlichen Pegel der Eingänge 10–12 und Inst/Gain
> behandelt [input_stage.md](input_stage.md).

## Anlass und Ziel

In Plasma erschien bisher als Fireface-Eingang nur „Analog Input 1/2“
(Aufnahmekanäle 0/1, Line In 1/2). Benutzt werden aber die Front-Eingänge
für Mikrofon und Instrument. Festgelegt wurde (Anwender, 2026-12-03):

- Das HiFi-Profil bietet **nur** die vier Front-Eingänge an, jeden als
  **Mono-Quelle**: „Analog Input 9“, „Analog Input 10“, „Analog Input 11“,
  „Analog Input 12“.
- „Analog Input 9“ ist innerhalb des Fireface die bevorzugte Quelle.
- „Analog Input 1/2“ entfällt. Line In 1–8, AES/EBU und ADAT bleiben im
  Profil „Pro Audio“ der Karte erreichbar.
- Die sechs Ausgänge bleiben mit Namen, Kanälen und Prioritäten
  unverändert.
- Gain, Hi-Z/Instrument und 48 V werden am Gerät eingestellt und von
  keiner Software berührt. Die Hardwareregler für Gain und
  Kopfhörerlautstärke funktionieren (Anwender); es gibt keine
  Mixer-Anwendung und keine Kopplung zwischen KDE- und Hardware-Reglern.

**Warum mono:** An jeder Front-Buchse hängt in der Regel ein eigenes
Mikrofon oder Instrument. Ein Stereopaar 9/10 würde zwei unabhängige
Signale auf links und rechts legen. Mono-Quellen über SplitPCM sind in
alsa-ucm-conf üblich (z. B. Focusrite Scarlett, MOTU M2/M4, Audient iD14).

## Messung der Kanalzuordnung (2026-12-03)

Bis dahin war nur Line In 1 → Aufnahmekanal 0 gemessen (T2). Die
Zuordnung der Front-Eingänge stand nur als Erwartung im Profil.

**Aufbau:** Gerät im CC-Modus, Kubuntu 26.04.1, PipeWire 1.6.2,
WirePlumber 0.5.13. Aufgenommen wurde der versteckte 22-Kanal-Knoten
`alsa_input.hw_F80224047128_0` (Positionen `AUX0`–`AUX21`, laut
`pw-dump`), ohne Umrechnung (`stream.dont-remix`), je 6 s, nur lesend:
erst ohne Spiel, dann ein Instrument nacheinander an Input 9, 10, 11 und 12.
Gain, Hi-Z und 48 V blieben unverändert. Auswertung:
[`ff802-capture-levels.sh`](../tools/hw-test/ff802-capture-levels.sh)
(Spitzen- und RMS-Pegel je Kanal); Protokoll mit Prüfsummen der
Rohdaten: [hw_results/ff802-inputs-map-20261203-144523.txt](hw_results/ff802-inputs-map-20261203-144523.txt).

RMS-Pegel in dBFS (Kanäle 0–7 in allen Aufnahmen −114,5 … −115,9,
Kanäle 12–21 digital still):

| Aufnahme | Kanal 8 | Kanal 9 | Kanal 10 | Kanal 11 |
|---|---|---|---|---|
| Input 9 | **−14,4** (Spitze 0,0) | −97,5 | −111,3 | −114,5 |
| Input 10 | −84,4 | **−75,3** | −111,2 | −114,5 |
| Input 11 | −84,4 | −97,6 | **−89,1** | −114,5 |
| Input 12 | −84,4 | −97,5 | −111,3 | **−73,2** |
| Grundrauschen des Kanals | −84,4 | −97,5 | −111,2 | −114,5 |

**Ergebnis (nachgewiesen):** Input 9 → Kanal 8, Input 10 → Kanal 9,
Input 11 → Kanal 10, Input 12 → Kanal 11. In jeder Aufnahme liegt genau
ein Kanal deutlich über seinem Grundrauschen (+22 dB bis +70 dB), für jede
Buchse ein anderer; alle übrigen Kanäle ändern sich um höchstens 0,3 dB.
Das Grundrauschen eines Kanals ist sein Pegel in den Aufnahmen der anderen
Buchsen; es unterscheidet sich je Kanal, weil die Gain-Regler verschieden
standen.

**Hinweise:**

- In der Aufnahme „still“ trug Kanal 8 bereits ein Signal (−19,9 dB RMS,
  ansteigend): Das Instrument an Input 9 war nicht still. Das ändert die
  Zuordnung nicht, weil das Grundrauschen aus den anderen Aufnahmen kommt.
- Input 9 erreichte 0,0 dBFS Spitze, war also übersteuert. Das ist eine
  Frage der Gain-Einstellung am Gerät, nicht des Profils.
- Ein erster Versuch mit WAV-Dateien scheiterte („Format not recognised“,
  22 Kanäle mit `AUX`-Positionen); deshalb Rohdaten mit `--raw`.

## Umsetzung

**Profil** ([Fireface-802-HiFi.conf](../audio/ucm2/USB-Audio/RME/Fireface-802-HiFi.conf)):

- Neu: SplitPCM `ff802_mono_in` (Aufnahme, 1 Kanal, 22 Hardwarekanäle,
  Positionen `MONO`). Entfernt: `ff802_stereo_in` und das Gerät `Line 5`.
- Vier Geräte:

  | UCM-Gerät | Name in alsa-lib/PipeWire | Bezeichnung | Kanal | Priorität |
  |---|---|---|---|---|
  | `Mic 1` | `Mic1` | Analog Input 9 | 8 | 200 |
  | `Mic 2` | `Mic2` | Analog Input 10 | 9 | 190 |
  | `Mic 3` | `Mic3` | Analog Input 11 | 10 | 180 |
  | `Mic 4` | `Mic4` | Analog Input 12 | 11 | 170 |

  In Plasma: „Fireface 802 (24047128) Analog Input 9“ usw., Knotennamen
  `alsa_input.usb-RME_Fireface_802_…-00.HiFi__Mic1__source` usw.
- Der Wiedergabeteil ist **textgleich** mit 0.3.1 (sechs Geräte, Kanäle,
  Prioritäten 255/200/192/191/190/189, SplitPCM `ff802_stereo_out`).
- Die Kopfkommentare beider Profildateien nennen die gemessene Zuordnung.
  Die Markierung bleibt `FF802-CHANNEL-MAP: UNVERIFIED`, weil sie sich auf
  die Wiedergabe bezieht (nur Out 1/2 gemessen); ergänzt um „capture
  8..11 verified“.

**Nicht geändert:** Ausgänge, Mixer-Initialisierung (v4, 168 Register,
Input 9 auf allen Ausgängen mit 30 %), Direct Monitoring, die Pakete
`ff802-cc` und `ff802-cc-auto`, PipeWire- und WirePlumber-Konfiguration
(es gibt keine).

**Folgen für bestehende Einstellungen:**

- Programme, die auf „Analog Input 1/2“ aufgenommen haben, verlieren ihr
  Ziel. WirePlumber wählt dann die Standardquelle.
- Eine gespeicherte Standardquelle „Analog Input 1/2“ gibt es nicht mehr.
  Innerhalb des Fireface hat „Analog Input 9“ die höchste Priorität. Ob
  sie auch systemweit Standard wird, entscheiden die Prioritäten der
  anderen Geräte und eine vom Nutzer gewählte Standardquelle.
- Line In 1–8 gibt es nur noch im Profil „Pro Audio“; dort fehlen die
  sechs benannten Ausgänge.

## Automatische Tests

| Test | Was neu geprüft wird |
|---|---|
| `ucm_profile_static` | genau zwei SplitPCM (`ff802_stereo_out` FL/FR, `ff802_mono_in` MONO), kein `ff802_stereo_in`; zehn Geräte mit Kanal, Bezeichnung und **festen Prioritäten** aller Geräte; Mono-Geräte ohne zweiten Kanal; `Mic 1` höchste Aufnahme-, `Headphones 1` höchste Wiedergabepriorität |
| `ucm_alsa_syntax` | alsa-lib-Parser findet zehn Geräte |
| `ucm_alsa_eval` | echte alsa-lib 1.2.15.3: Geräte, `dump` und `dump` mit SplitPCM stimmen mit den Vorlagen überein (neu erzeugt); `_alibcfg`: `ff802_mono_in` als dsnoop, 22 × FL/FR und 22 × MONO |
| `ucm_t1_script` | Host-Skript T1 erwartet zehn Geräte, Mono mit `ChannelPos0 MONO`; neue Gegenproben: fehlendes Eingangsgerät, falscher Kanal, falsche Priorität, falsche Position |
| `pw_integration` | PipeWire 1.6 / WirePlumber 0.5: genau vier Quellen `Mic1`–`Mic4` mit Bezeichnung, `[ MONO ]`, Split-Positionen `[AUX8]`–`[AUX11]`; jede Quelle liefert genau ihren Hardwarekanal; Standardquelle `Mic1`; sechs Sinks unverändert; Host-Skript T3 erkennt vier Quellen |
| `deb_package` | Paket 0.4.0~dev1, Inhalt bytegleich mit den Quellen, Upgrade |
| `capture_levels_script` | Auswerteskript mit erzeugten Rohdaten (0/−20/−40 dBFS, Stille, mono, unvollständiger Rahmen) |

## Hardwaretest (gemeinsam, noch auszuführen)

Vorher: Rückfallpaket 0.3.1 lokal vorhanden
(`build-release-v0.5.0-rc2/ff802-ucm-profile_0.3.1_all.deb`, SHA-256
`842ea4fc230c875d97a8369933abf535634c686f3302ca97c4535eb68deeca1c`).

1. Paket installieren, Fireface einmal aus- und wieder einstecken (das
   Profil wird beim Erkennen der Karte geladen).
2. `FF802_T3_OUT=<neuer Ordner> tools/hw-test/ff802-t3-host.sh verify`:
   sechs Sinks wie bisher, genau vier Quellen mit Split
   `[AUX8]`–`[AUX11]`. Ein neuer Ausgabeordner, damit keine alte Referenz
   mit „Analog Input 1/2“ verglichen wird.
3. Plasma: genau vier Fireface-Eingänge „Analog Input 9“–„12“, kein
   „Analog Input 1/2“; die sechs Ausgänge unverändert.
4. Aufnahme über jede Quelle (`pw-record --raw --format s32 --channels 1`),
   Instrument jeweils an der zugehörigen Buchse; Auswertung mit
   `ff802-capture-levels.sh <datei> 1`.
5. Musikwiedergabe auf den Ausgängen, Direct Monitoring von Input 9 und
   die Mixer-Initialisierung wie bisher.

## Rückweg

```sh
sudo apt install --allow-downgrades ./ff802-ucm-profile_0.3.1_all.deb
```

Danach das Fireface einmal aus- und wieder einstecken. Die Ausgänge
behalten ihre Namen; „Analog Input 1/2“ ist wieder da, die vier
Mono-Quellen entfallen.

## Ergebnis des Hardwaretests (2026-12-03, Anwender)

- `ff802-t3-host.sh verify`: `verify PASSED (verify-02)`; Profil nach
  Ab- und Anstecken übernommen, ohne Neustart der Audiodienste.
- Sechs Ausgänge unverändert, gespeicherte Lautstärken erhalten.
- Vier Mono-Quellen, „Analog Input 1/2“ entfernt.
- Zuordnung durch Aufnahmen über die Quellen bestätigt: Analog Input 9 →
  `Mic1` → AUX8, 10 → `Mic2` → AUX9, 11 → `Mic3` → AUX10, 12 → `Mic4` →
  AUX11.
- Bass nacheinander an Input 9–12, alle vier Quellen gleichzeitig
  aufgenommen, RMS der zugehörigen Quelle: −25,9 / −74,6 / −90,8 /
  −75,9 dBFS (Spitze −9,6 / −59,2 / −76,7 / −60,5). Wahrscheinliche Ursache
  der niedrigen Pegel von 10–12: Inst aus (TS-Klinke nur mit Inst aktiv), siehe
  [input_stage.md](input_stage.md).
