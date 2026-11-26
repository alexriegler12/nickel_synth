# RM-4 monophonic ringtone interpreter

The original Nokia 2300 v8.11 command interpreter is at `01081E70` in the
big-endian ARMv4T MCU image (base `01000000`). All 31 recovered legacy PPM
tone records were executed through this original routine, its initializer,
repeat setter, note-route classifier and control dispatcher. The C89 reader
in `nktone.c` implements the factory and synthetic-tested single-slot scheduling semantics, including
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
The portable offline reader accepts raw command streams without requiring
the factory header, requires a final stop, rejects nested inner loops and
zero/FF inner counts, and caps expansion to `NICKEL_TONE_LIMIT` commands.
The open API requires a finite initial outer pass count; any resulting
indefinite restart is still bounded by the command budget. These are
deliberate safety bounds.

The original note ID calculation is `((opcode - 0x40) * scale) / 10`, at
`01082040`. The default slot scale is 10. Notes advance the nominal audio
timestamp by `5 * duration` (010820D6), and request timer 0x13 with the raw
byte duration. The previous 8 ms hypothesis was incorrect. The host preview
uses five milliseconds per duration unit, consistent with the NRT timestamp
model; exact wall-clock timing of the complete OS is not established by this
isolated trace. The reader accepts the full positive note range 40–A8
and the other note-dispatch aliases described below, with scale 1–10.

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

## Previously unused commands: complete opcode dispatch audit

The full 17-entry halfword jump table at `01081EA0` and its default branch
were decoded. Synthetic streams exercised the original instructions, not a
replacement bytecode model. The following entries were absent as decoded
commands from all 31 factory streams:

| Byte | Operand(s) | Recovered behavior | Handler |
|---|---|---|---|
| 01 | byte | Set slot byte +15 (except slot 5); expose explicit value | 01081EC6 |
| 03 | duration | Alias of general note decoder, produces wrapped signed ID | 01082022 |
| 04 | command, delay | DSP request; FF substitutes slot mode; pass gain or FF if disabled | 01081F94 |
| 08 | count | Initialize shared +24 counter if FF; decrement if nonzero, otherwise increment gain to max 9 and reload | 01081F4A |
| 0C | — | Same single-byte skip as 00 | 01081EC2 |
| 0D | — | Wait at current byte if mode FIFO empty (unless slot state is 1); normal slot state becomes 3 | 01081FF4 |
| 0E | — | Consume mode from FIFO into slot +18 and run 07; skip if FIFO empty | 01081EFE |
| 0F | — | Set global byte +1 to 1 | 01082010 |
| 10 | — | Clear global byte +1 to 0 | 01082018 |
| 11–3F | duration | General decoder accepts negative differences from 40, truncates division toward zero and wraps ID to byte | 01082022 |
| AA | duration | Emit current slot mode itself as the tone ID | 0108203C |

The 04 request calls `010FC6C2` with the selected command and gain. Delay
zero continues interpretation in the same service invocation; nonzero
requests timer 13 and yields, **without incrementing the nominal audio
timestamp**. The C event contains this requested delay separately from
its nominal timestamp. Its physical DSP effect is not synthesized.

The 08 countdown is the same byte used by 09. For F2 mode, 09 arms the
ramp only when current gain is nine, starting at six rather than zero.
F0 mode skips note audio routing but still calculates durations and IDs.
These mode branches were confirmed by fresh original instruction execution.

The queue at `01081E14` has 32 byte entries; operation 1 pushes, 2 pops,
3 queries the count, and 4 clears it. Synthetic tests execute the original
push routine and observe the interpreter's actual pop/query branches. A
wait is resumed by injecting the next byte and dispatching again. The
standalone reader deliberately has a per-instance queue instead of the
original global multi-slot queue.

The entire note dispatch set is 03, 11–A8, AA (154 byte values). 40–A8
are ordinary nonnegative IDs; 03 and 11–3F are unusual signed aliases,
and AA is mode-dependent. At scale 10, 03 maps to 195, 11 maps to 209,
3F maps to 255, and AA in F1 mode maps to 241. For these out-of-range
IDs the original routing classifier returns the DSP path. They must not
be passed to the MCU NRT frequency table (valid IDs 0–104). All 86
remaining reserved values (A9, AB–FF) terminate original playback;
the portable reader instead reports invalid input. All 256 byte values
are thus classified; this is not a claim of exhaustive state coverage.

### Portable API for synthetic/extended streams

Use `nickel_tone_set_mode(&tone, 0xf2)` before reading if a different mode
is required. `nickel_tone_push_mode(&tone, 0xf1)` supplies FIFO input;
`NICKEL_TONE_FIFO` can be 0–32 (default 32). A return of
`NICKEL_TONE_WAIT` in `event.kind` means the application should stop
reading, wait for an external mode byte, push it, and call next again.
Do not busy-loop. `NICKEL_TONE_DSP` exposes the explicit DSP request (04):
`event.value` is the resolved command and `event.duration` is the delay
in modeled five-unit increments. This is not a normal MCU note event.
A NOTE/REST event retains the mapped ID even if the original would route
it away from the MCU. Applications must handle `tone.mode == 0xf0` and
IDs >=105 as external/suppressed routes as appropriate. The example PCM
player fails closed on unsupported routes or waits. 01, 08, 0E, 0F and
10 emit CONTROL events with their resolved operand; 00, 02, 05, 06, 07,
0C and unsuccessful 0E are silent structural commands. `slot_flags`
records the last explicit 01 value, not automatic hardware route bits.

### Tests and remaining boundaries

20 synthetic streams passed fresh original execution and portable replay,
including 545 exact extended event rows and 83,405 original instructions.
The full note set was swept at scales 1, 3 and 10; all 86 reserved bytes
were separately executed in the original and rejected by the safe reader.
Six further normal-ARM synthetic streams passed complete original digital
PCM comparisons (253,600 samples). Factory 31/31 PCM and 63 route/profile
regressions remain unchanged. See `EXTENDED_TESTS.txt` for the fresh logs.

The single-slot model uses slot 2, gain enabled, no accessory, and the same
nominal clock as the earlier oracle. Original slot-5 configuration exceptions,
slot-state-1 wait bypass, disabled-gain DSP calls, concurrent slots, physical
control effects and real scheduler timing are not replicated as handset
services. The firmware's 0B handler can rewind three bytes and yield after
a zero-duration command; this special service continuation is deliberately
rejected, as are nested/indefinite inner repeats and malformed sources.
A zero-duration note followed by a timed note is supported and tested.
No waveform is invented for DSP commands. Complete handset behavior and
exhaustive state-space equivalence are not claimed.

## Reproduction

```
make tone-render tone-ext-check
python3 tools/check_tone_extended.py --firmware /path/to/decoded-mcu.bin
make tone-pcm-render fast-oracle
python3 tools/check_tone_extra_pcm.py --firmware /path/to/decoded-mcu.bin --fast build/fastthumb.so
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
