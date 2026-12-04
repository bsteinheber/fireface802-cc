# fireface802-cc v0.6.0

For the **original RME Fireface 802** (not the 802 FS) on Linux, tested
with one unit on Kubuntu 26.04.1 LTS.

## Packages

| Package | Version | Changes since v0.5.0 |
|---|---|---|
| `ff802-cc` | **0.6.0** | `enable` and `disable` without typed confirmation; all checks stay |
| `ff802-cc-auto` | **0.3.0** | mixer initialisation v5 (204 registers: direct monitoring of the front inputs 9-12); new program `ff802-input` (Inst of inputs 9-12); `--apply` without typed confirmation; rollback `ff802-mixer-init --rollback-v5` |
| `ff802-ucm-profile` | **0.4.0** | four mono inputs "Analog Input 9".."12" instead of "Analog Input 1/2"; the six outputs unchanged |

Checksums: `SHA256SUMS` of the release. Verify with
`sha256sum -c SHA256SUMS`.

## What is new

**Four mono inputs.** The HiFi profile offers the four front
microphone/instrument inputs as separate mono sources "Analog Input 9" to
"Analog Input 12" (capture channels 8-11, measured on the unit); Analog
Input 9 is the preferred input of the Fireface. "Analog Input 1/2" is no
longer offered; the line inputs 1-8, AES/EBU and ADAT stay available in
the "Pro Audio" profile. The six stereo outputs keep their names,
channels and priorities.

**Direct monitoring of all four front inputs.** The optional mixer
initialisation (configuration `ff802-mixer-init-v5`, 204 registers,
checksum `0xCB67AE61`) adds Input 10, 11 and 12 -> all twelve outputs at
30 %, like Input 9 before. The 168 registers of v4 are unchanged and sent
first.

**Inst switch for the front inputs.** Without "Inst" a front input uses
its XLR socket only; an instrument in the TS jack is then not heard and
its gain knob seems to do nothing ("Inst. Switches inputs 9 to 12
individually from XLR to the TS jack", RME user's guide). The unit has no
button for it. `ff802-input --inst <9..12> on|off --apply` switches it;
the INST LED shows the real state (nothing can be read back). The unit
keeps the setting over reconnects, mode changes and power cuts.
`ff802-input` never switches 48 V phantom power and cannot set the gain
(front knobs).

| Control | Where | Acts on |
|---|---|---|
| Gain | knob on the unit | analog level: recording and monitoring |
| Inst | `ff802-input` | which socket is the source (LED) |
| Recording level | source volume in Plasma/PipeWire | only the recording |
| Direct monitoring | mixer initialisation, fixed 30 % | only what you hear, no latency |

**No typed confirmations.** `ff802-cc enable`, `ff802-cc disable`,
`ff802-mixer-init --apply`, `ff802-cc-auto mixer-init apply` and
`ff802-input --apply` no longer ask for `ENABLE`, `DISABLE` or `SEND` and
no longer need a terminal: the command (or `--apply`) authorises the
write. All technical checks stay: device identity and descriptors, the
hub port, the automation state, running audio, register allow-lists, the
lock, the MIDI port and card, and a final re-check right before sending;
every write is sent once and never retried. Without `--apply`,
`ff802-input` and `ff802-mixer-init` only do a dry run. Permissions are
unchanged (`sudo` for `ff802-cc`, polkit for `ff802-cc-auto on/off`). The
historical hardware test programs in `tools/hw-test/` (not installed)
still ask for a typed confirmation.
Exit codes: `ff802-cc` no longer uses 2 for "no terminal"; 5 now means
"the final re-check before sending failed" (or writes disabled).

**Way back to v0.5.0.** Downgrading does not change the unit: v0.5.0
does not write the 36 routings of Input 10-12. Before downgrading, run
`ff802-mixer-init --rollback-v5 --dry-run` and `--apply` (exactly these
36 registers to off, nothing else), then install the v0.5.0 packages.

## Tested

- Automated: 87 tests in the dev container without hardware (simulated
  USB, sysfs, ALSA sequencer, PipeWire; package installation in an
  isolated root; reproducible package builds), including `ff802-cc`
  enable/disable without a terminal.
- On the unit (2026-12-03/04, development builds 0.3.0~dev1 and
  0.4.0~dev1, `ff802-cc` 0.5.0): the four mono inputs and their channels;
  recording through each source (at least 62 dB to the other sources);
  direct monitoring of all four inputs; Inst on for all four, off/on for 9
  and 12; Inst kept over reconnect, mode change and power cut; gain knobs;
  manual and automatic switching; mixer initialisation v5 twice after
  reconnect, software mode switch and power cut; six outputs, volumes and
  default output unchanged.
- On the unit (2026-12-04, release candidate RC1 = these packages built
  from commit `bd41d62`): installation; automatic switch, port reset and
  mixer initialisation v5 twice after a power cycle; `ff802-cc disable`
  (refused while audio was running, then done) and `enable` with port
  reset, both with stdin from `/dev/null`; `ff802-input --inst 12
  off|on --apply` and `ff802-mixer-init --apply` without prompt;
  `--rollback-v5` (Input 10 no longer heard) and restoration of v5;
  recording at Input 10 (other sources at least 47 dB lower);
  `ff802-t3-host.sh verify` passed.

## Known limitations

- The mixer is never read; nothing can be read back from the unit. The
  INST LED is the only display of the Inst state.
- Direct monitoring happens inside the unit: it is not shown in the level
  meters of the desktop and not changed by the desktop volume.
- `--rollback-v5` switches off exactly the 36 routings added by v5; it does
  not restore any earlier mixer state of the unit.
- `ff802-input` and `ff802-mixer-init` need the ALSA sequencer: run them as
  the logged-in desktop user.
- Summing in direct monitoring is calculated, not measured: four inputs
  at full scale give +1.6 dBFS per output, with music at 0 dB up to
  +6.8 dBFS. Only one input at a time was tested; the internal headroom
  is not known. Keep the gains moderate with several inputs.
- Once, right after installing 0.3.0~dev1, a power cycle did not start
  the initialisation (no `SYSTEMD_WANTS` on the device); not reproduced,
  cause unknown. Replug the cable or run `ff802-cc-auto mixer-init apply`.
- A single pass right after power-on was not fully effective in an
  earlier test; the service sends the list twice.
- With the initialisation on, Phones 9-12 are at 0 dB and Input 9-12 are
  on all outputs: keep volumes low, no microphone in front of speakers.
- One unit, one computer, Kubuntu 26.04.1 only; USB only.

Details (German): [input_stage.md](input_stage.md),
[audio_inputs.md](audio_inputs.md), [mixer_init.md](mixer_init.md),
[packages.md](packages.md).
