# RM-4 monophonic ringtone interpreter

The original Nokia 2300 v8.11 command interpreter is at `01081E70` in the
big-endian ARMv4T MCU image (base `01000000`). All 31 recovered legacy PPM
tone records were executed through this original routine, its initializer,
repeat setter, note-route classifier and control dispatcher. The C89 reader
in `nktone.c` implements the corpus-observed scheduling semantics, including
pitch scaling and a discrete gain ramp. It uses no emulator at runtime.

## Commands verified across the recovered corpus

| Byte | Operand | Interpretation | Firmware address |
|---|---|---|---|
| 00 | — | No operation | 01081EC2 |
| 02 | FC in corpus | Slot configuration byte (+16), except slot 5 | 01081ED2 |
| 05 | count | Set/re-enter a single repeat counter | 01081EDC |
| 06 | — | Repeat back to 05 while counter remains | 01081EF4 |
| 07 | — | Repeat entire stream or proceed to next command | 01081F0A |
| 09 | — | Arm one-time rising gain timer (normal mode F1) | 01081F1E |
| 0A | one byte | Dispatch hardware/control command | 01081F76 |
| 0B | — | Stop / cleanup | 01081FDE |
| 40 | duration | Rest (tone ID zero) | 01082022 |
| 6E–A2 | duration | Note (actual corpus range) | 01082022 |

Every recovered stream starts `00 02 FC 09` and ends `07 0B`. The original
inner loop count is initialized when zero and decremented at entry, with FF
representing indefinite repeat; it is **not a nested loop stack**. The outer
repeat count is a separate slot byte (+27), zero meaning indefinite repeats.
The portable offline reader requires finite repeats, validates the header
and terminator, rejects nesting, rejects unsupported opcodes, and caps
expansion to `NICKEL_TONE_LIMIT` commands. These are deliberate safety bounds.

The original note ID calculation is `((opcode - 0x40) * scale) / 10`, at
`01082040`. The default slot scale is 10. Notes advance the nominal audio
timestamp by `5 * duration` (010820D6), and request timer 0x13 with the raw
byte duration. The previous 8 ms hypothesis was incorrect. The host preview
uses five milliseconds per duration unit, consistent with the NRT timestamp
model; exact wall-clock timing of the complete OS is not established by this
isolated trace. The portable reader accepts 0x40–0xA8 with scale 1–10.

In normal F1 playback, 09 resets the discrete gain to zero and arms timer
0x14 with argument 800. The actual task handler at `01082484` advances the
state 0 -> 2 -> 4 -> 6 -> 9 until it meets/exceeds the target. For example,
a target of five reaches six, not five. The oracle schedules this timer in
virtual time at 800 * 5 nominal units, with the gain timer dispatched first
on ties. The C reader reproduces that model; the physical gain transfer
function is outside this test. `nickel_tone_set_gain` sets the target before
reading events (default 5). `nickel_tone_open_ex` selects pass count and pitch
scale. The control opcode 09 remains visible even when the ramp is already
armed.

## Original hardware control dispatcher

0A is not a MIDI volume command. Its operand enters `01081C14`. The observed
operands are 01, 08, 0F, FE, F7 and 0A. The original code explicitly handles
01, 08, FE, F7 (and 0B outside this operand corpus); the default path returns
1, causing a call to `01068096` with the operand and slot mode byte. The
special cases manipulate global flag bits and call accessory/hardware
services. The oracle executes the dispatcher itself, with hardware service
boundaries modeled. The C reader emits raw operands so applications can
choose their own physical control implementation. Do not equate any of these
operands to a proven vibrator or LED action without peripheral analysis.

## Audio routing

At `01082094`, the original code calls classifier `01076DCA`. Depending on
configuration it invokes the ARM audio task wrapper `01076D4A`, or DSP-facing
`010FC58A`. The oracle exercises both original routing branches (configuration
index 0 and 5, respectively) and logs their arguments. The two configurations
produce identical nominal scheduling events, not necessarily identical PCM.
The ARM wrapper itself queries the current audio clock; its nominal timestamp
argument must not be confused with the timestamp in its outgoing task message.
The ARM message handler at `01076B5A` subsequently drives the NRT synth;
DSP waveform generation is not emulated.

## Further original opcodes

The jump table at `01081EA0` contains handlers for 01 (slot byte +15),
04 (DSP request with optional duration), 08 (stepwise gain increment),
0C (skip), 0D (state-dependent control), 0E (conditional repeat), and 0F/10
(global flag set/clear). AA has a separate mode-dependent tone-ID path.
These are disassembly observations, not validated portable features. They do
not occur in the 31 recovered streams as decoded opcodes and are not enabled
in the bounded C reader. Other mode variants (including F2 gain behavior),
concurrent slots and accessory-dependent branches remain outside the tests.

## Reproduction

```
make tone-render
python3 tools/check_tone_oracle.py
python3 tools/check_tone_oracle.py --firmware /path/to/decoded-mcu.bin
build/toneplay --schedule "ringtones/Monophonic/Do-mi-so.tone"
build/toneplay --notes "ringtones/Monophonic/Do-mi-so.tone"
```

`--schedule` columns: timestamp, opcode, mapped tone ID or control operand,
duration byte (zero for controls). `--notes` columns: timestamp, opcode,
mapped tone ID, duration byte, discrete gain. The CLI optionally accepts pass
count and pitch scale before the filename for these two options.

The archived traces come from instruction execution, not from the C reader.
The test verifies asset hashes and compares every row, including duration,
pitch and discrete gain; with a firmware file it also regenerates every
original trace. The original ROM hash is checked before execution. See
`TONE_TESTS.txt` for fresh results. Raw timers, route calls and gain-handler
observations are retained in the compressed archive.

The preview renderer uses the recovered schedule and NRT engine, but merges
consecutive equal IDs, ignores physical control actions and gain changes, and
adds a 100 ms tail. **It is not a firmware PCM equivalence test.** The 13
separate PCM reference comparisons remain in the synthesizer regression suite.

The distinct `--mcu` mode now submits the original 75-unit-delayed NRT queue
commands. All 31 factory monophonic streams passed fresh byte-for-byte MCU
PCM comparisons; see [complete MCU path](MCU_TONE_PCM.md). The original
PPM name records were also freshly checked; see [names](PPM_NAMES.md).
