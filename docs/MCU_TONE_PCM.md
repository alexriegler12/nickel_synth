# Complete monophonic MCU-path verification (RM-4 v8.11)

## Result

All 31 named monophonic PPM tone streams produce exactly the same digital
PCM as the original ARM ringtone interpreter, audio-task NRT handler and
synthesis renderer in the deterministic test environment described below.
The comparison is 16-bit little-endian mono PCM at 40 kHz (20 kHz internal
synthesis plus original interpolation), one pass, mode F1, slot 2, gain
threshold 5, pitch scale 10, one voice and a 64-record NRT queue. Every sample
and output length is compared; the 175 ms appended after the final request
includes the scheduling offset and a 100 ms observation tail. The tail is a
test window, not a claim about the original phone's stop/DMA behavior.

Fresh comparisons: **31/31; 11,470,400 samples; 601,441,152 original audio
wrapper/task/synthesis instructions**, excluding the separately executed tone
interpreter. There were 3,361 original ARM audio mailbox requests, including
the final stop for each tone. The pure-Python interpreter also executed the
entire `Tweet` path independently of the accelerated Thumb interpreter;
all 107,800 samples and the instruction count (6,267,961) matched. See
`TONE_PCM_TESTS.txt`. The archived reference file contains independently
captured original PCM SHA-256 values, sizes, mailbox messages, NRT scheduling
observations and counts (not all raw PCM bytes). Offline tests compare the
length and hash; fresh tests compare every byte.

## Original call path and observations

| Address | Recovered behavior |
|---|---|
| `01081E70` | Original monophonic interpreter, including original routing decision |
| `01076D4A` | ARM audio wrapper; allocates and sends 16-byte message |
| `010E50F4` | Audio clock service (modeled clock input) |
| `010E5F74` | OS message delivery (modeled mailbox boundary) |
| `01076954` | Audio task immediately after mailbox receive |
| `01076B5A` | Type-4 NRT message dispatch and lazy synth initialization |
| `01076C4E` | NRT command scheduling, adds 75 timestamp units |
| `010764AA` / `01076560` | Original note-on/off queue functions |
| `0107638C` | Original PCM renderer |

The type-4 message is big-endian, with the tone ID at +0 (u16), message type
4 at +2 (u16), the result of the OS clock service at +4 (u32), ringtone
slot descriptor pointer at +8 (u32; zero for final stop), and mode at +12
(u32). The original wrapper does **not** copy the interpreter's incidental
r3 timestamp; it asks the clock service. The audio task adds 75 to the
message clock before calling NRT. It initializes the engine with one voice
and ROM instrument 7. The task stack contains the live descriptor pointed
to by the synthesizer; it must persist across mailbox dispatches. Running
the renderer or wrapper with that stack as scratch corrupts the descriptor
and can falsely produce silent references.

The native NRT queue inserts a release one tick before a changed tone, and
coalesces repeated tone IDs. It uses the original frequency table and fixed
synthesis gain. The portable `--mcu` mode submits note/rest requests using
`nickel_nrt_queue_on` and `nickel_nrt_queue_off` instead of immediate live
note commands. This is the intended integration pattern for embedded callers:
initialize once with `nickel_nrt_init(&synth,1)`, submit every decoded note or
rest at `event.timestamp+75`, render the duration via `nickel_render_tick`,
and submit the final rest. Offset timestamps by the starting engine clock
when playing into an already running timeline. Forward control events and
gain changes to the platform's hardware layer as appropriate.

The original queue capacity is 64. A 32-entry port build also matches all 31
archived PCM digests and lengths; 16 and the default 8 entries are insufficient
for all of the original rapid notes (e.g. Caprice). Smaller configurations
can still use immediate preview or a scheduling strategy with reduced lookahead;
those configurations are not claimed equivalent to this original profile.

## Oracle model and limitations

`research/tone_pcm.py` executes the real interpreter in the existing ARMv4T
emulator, then replays its observed ARM-route wrapper calls into a second
instance of the same original ROM. The second instance executes the actual
message wrapper and dispatches each real message through the original task
from the instruction immediately after mailbox receive, retaining its task
frame. The original constructor and NRT queue routines are executed. The
original renderer is invoked for contiguous intervals of up to 50 ticks,
with boundaries also at incoming message times. All synthesis arithmetic,
envelopes, oscillators and mixing execute original machine instructions.

Modeled boundaries: memory allocation/free, clock, OS mailbox and timer
services, physical gain/DSP output calls, and DAC/DMA scheduling. The clock
service returns the interpreter's nominal request timestamp; the model maps
one unit to one NRT control tick. This is not a full OS boot or a measurement
of real handset time. The 75-unit lookahead is from original task code.
The pre-peripheral PCM is verified, **not** the speaker waveform, physical
volume ramp, analog gain curve, DSP alternate route, or actual real-time
scheduler jitter. The bounded interpreter now classifies all opcode values and supports
the tested single-slot control commands, with safe input restrictions; `fastthmb.c` is a host-only accelerator, not runtime synth code.
The port never links the emulator. The extended control corpus adds six
fresh MCU PCM comparisons (253,600 samples); see `EXTENDED_TESTS.txt`.

## Reproduction

```
make tone-pcm-check                # standalone archived PCM length/hash tests
make tone-pcm-render
build-mcu/toneplay --mcu "ringtones/Monophonic/Do-mi-so.tone" > tone.s16le
ffplay -f s16le -ar 40000 -ac 1 tone.s16le

# Fresh original firmware execution (optional fast Thumb path):
make fast-oracle
python3 tools/check_tone_pcm.py --build build-mcu --firmware /path/to/mcu.bin \
    --fast build/fastthumb.so --jobs 4
# Pure Python reference (much slower):
python3 tools/check_tone_pcm.py --build build-mcu --firmware /path/to/mcu.bin \
    --tone Tweet
```

The firmware SHA-256 is checked before execution. Use `--capture` to write
new independent results; do not overwrite the shipped archive casually.
