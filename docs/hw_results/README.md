# Protokolle der Hardwaretests

Unveränderte Protokolldateien der Testprogramme, wie sie auf dem
Kubuntu-Host erzeugt wurden.

| Datei | Test | Ergebnis | SHA-256 |
|---|---|---|---|
| [ff802-mixer-e1-20261123-183323.log](ff802-mixer-e1-20261123-183323.log) | E1, Lauf 1 | NOT CONFIRMED (Exit 5) | `efba81abe6d31eb287c369a9bfe165669903073f3977fa11ee0ddfd13fc6dbad` |
| [ff802-mixer-e1-20261123-184341.log](ff802-mixer-e1-20261123-184341.log) | E1, Lauf 2 | PASSED (Exit 0) | `3fb070a5e7e6d4699a22385814a0bd206003f59cbb8f4f5d7afcc4171db080bf` |
| [ff802-inputs-map-20261203-144523.txt](ff802-inputs-map-20261203-144523.txt) | Kanalzuordnung Input 9–12 (Auswertung der Rohaufnahmen, mit deren SHA-256) | Input 9–12 → Kanal 8–11 | `5fa66c015888fa461e75ab6e9fba5dca1524b1af6a937df759c0827642b1f42e` |
| [ff802-inputs-hwtest-20261204.txt](ff802-inputs-hwtest-20261204.txt) | Aufnahme der vier Quellen, Inst an, Bass an Input 10/11/12, Gain Input 10 Mitte/Minimum (Auswertung, mit SHA-256 der Rohdaten) | bestanden: ≥ 62,4 dB Abstand; Gain −20,1 dB | `03b042e3a602d1688ef3c323bc4e7baa474a98c627c22d9dbbe18b5e1a03bdd7` |
| [ff802-t3-verify-20261204.txt](ff802-t3-verify-20261204.txt) | `ff802-t3-host.sh verify` mit 0.4.0~dev1 (Originalprotokoll) | verify PASSED | `e85ed5359a0f28bba21146939a344e5d89e18d898af8c5a5d98046a8a1d2ecef` |
| [ff802-rc1-hwtest-20261204.txt](ff802-rc1-hwtest-20261204.txt) | Abnahme RC1 v0.6.0: Aufnahme der vier Quellen nach Rollback und Wiederherstellung von v5, Bass an Input 10 (mit SHA-256 der Rohdaten) | bestanden: ≥ 47,4 dB Abstand | `c0452c24ab41ce5d98a7f79bf068c9891dc78d87783b28da11e4b49b20e47be7` |
| [ff802-t3-verify-rc1-20261204.txt](ff802-t3-verify-rc1-20261204.txt) | `ff802-t3-host.sh verify` mit 0.4.0 (RC1, Originalprotokoll) | verify PASSED | `1941f38ddc34888fcc9a0c9f6a71926311c6de706d3eaec137dbd3e96426eda9` |

Auswertung: [../mixer_e1.md](../mixer_e1.md), [../audio_inputs.md](../audio_inputs.md),
[../input_stage.md](../input_stage.md). Die Rohdaten (Aufnahmen) liegen nicht im
Repository, sondern in den lokalen Archiven `build-archive-inputs-20261204/` und
`build-archive-rc1-20261204/` (mit
Manifest und SHA256SUMS).
