# nickel_synth

<p align="center">
  <img src="docs/images/nickel-synth.png" alt="nickel_synth — Nokia 2300 (RM-4) synthesis engine; portable C89 implementation with verified reference tests" width="100%">
</p>

A standalone, fixed-point, ANSI C89 reconstruction of the Nokia 2300 (RM-4
v8.11) ROM synthesizer, intended for resource-constrained embedded systems.
It is independent of the later Series 30 DLS synthesizer and codec registry.
The original 14 ROM instrument definitions (seven melodic and seven
percussion definitions), waveforms, sample data, GM approximation map,
linear envelope behavior and native mixer are retained.

Two modes are deliberately separated:

- **RM-4 compatibility (default):** preserves the original 20 kHz internal
  engine, two layers per voice, six voices, 40 kHz interpolated PCM and
  firmware-specific MIDI timing, channel-16 notification and NRT behavior.
- **Embedded GM approximation:** opt in with `NICKEL_GM_APPROX=1`. Missing program
  mappings fall back to a melodic sound, unmapped percussion keys select a
  nearby approximate drum, channel 16 becomes melodic, note-off/sustain
  behavior is improved, and standard fractional MIDI timing and ±2-semitone
  pitch bend are enabled by default. This is intentionally not a complete GM
  sound set or GM Level 1 conformance claim.

The library has no heap allocation, floating point, `libm`, DLS parser, OS
calls, firmware emulator or dependency on the parent repository. All runtime
state is caller-owned; immutable data can live in flash. Host applications
may allocate file buffers, but the synth never allocates them.

**[Quick start](#build-and-listen) · [Live MIDI](#live-synthesis-no-midi-file-required) · [Configuration](#configuration) · [Ringtones](#factory-ringtones) · [Validation](docs/VALIDATION.md) · [Reverse engineering](docs/REVERSE_ENGINEERING.md)**

The banner’s bit-exact verification claim refers to the tested reference
configurations and fixtures, not all possible inputs or physical handset output.

## Build and listen

```sh
make test render nrt-render
build/render song.mid 6 > song.s16le
ffplay -f s16le -ar 40000 -ac 1 song.s16le
```

The file renderer accepts a MIDI file and optional voice count, or the voice
count followed by a part-0 instrument override (0..14), volume (0..65535), and
signed transpose (-128..127). PCM is little-endian in the host utility; the
library itself returns numerical samples independent of machine endianness.

For the AVR128DB28, start with the unchanged native synthesis rate but turn off
2x output interpolation and enable the 8-bit multiplier path. For example:

```sh
make BUILD=bavrhost CONFIG='-DNICKEL_OUTPUT_2X=0 -DNICKEL_MUL8=1' test render
bavrhost/render song.mid 6 > song.s16le
ffplay -f s16le -ar 20000 -ac 1 song.s16le
```

That command builds a host test of the AVR arithmetic configuration, not an
AVR executable. The actual AVR build uses a recent AVR-GCC and AVR-LibC:

```sh
make BUILD=bavr CC=avr-gcc AR=avr-ar \
 CFLAGS='-mmcu=avr128db28 -Os -std=c89 -pedantic-errors -Wall -Wextra -ffunction-sections -fdata-sections' \
 CONFIG='-DNICKEL_OUTPUT_2X=0'
```

Use the same configuration in every application translation unit. If your
firmware uses `-flto`, build the library with matching flags. The example
`examples/avrdb28` is a DAC streaming benchmark with an interrupt-driven
ring buffer, 24 MHz clock setup and underrun/cycle counters. See
[AVR integration](docs/AVR.md) for limitations and how to measure real-time
performance. The AVR128DB28 example was not compiled or run on that device in
this environment.

## Live synthesis (no MIDI file required)

```c
#include "nickel.h"

static Nickel player;
static nickel_i16 output[NICKEL_RATE / 1000UL * (1UL + NICKEL_OUTPUT_2X)];

int start(void)
{
    if (!nickel_live_init(&player, 0, (unsigned int)(NICKEL_RATE / 1000UL)))
        return 0;
    nickel_event(&player, 0xc0, 0, 0);       /* program 0 */
    nickel_event(&player, 0x90, 60, 100);    /* middle C */
    return 1;
}

long audio_tick(void)
{
    return nickel_render_tick(&player, output,
                          (unsigned int)(sizeof(output) / sizeof(output[0])));
}

void release_note(void)
{
    nickel_event(&player, 0x80, 60, 0);
}
```

Call `audio_tick()` at tick boundaries or fill a producer/consumer buffer in
advance. Send the actual PCM sample stream to the DAC/PWM at `NICKEL_OUTPUT_RATE`.
Do not call the engine concurrently from an audio interrupt and a MIDI ISR;
queue incoming MIDI events outside the engine and deliver them at the next
control tick. Live `nickel_event` and part changes return 0 if a tick is partially
rendered. `nickel_render` handles arbitrary chunks without advancing the envelope
more than once per tick. `nickel_idle` detects release completion; live rendering
continues producing silence when idle.

## Configuration

Every option is independent except for the stated defaults and dependencies.
No change to the original ROM bank is required to scale RAM or CPU usage.

| Macro | Default | Meaning |
|---|---:|---|
| `NICKEL_VOICES` | 6 | Maximum logical voices, 1..64; runtime limit also possible. More than six is an extension. |
| `NICKEL_LAYERS` | 2 | Two source-derived layers, or one for very small CPUs. |
| `NICKEL_RATE` | 20000UL | Internal sample rate, 8000..40000 Hz. |
| `NICKEL_OUTPUT_2X` | 1 | Output two words per internal sample; disable for lower CPU/bandwidth. |
| `NICKEL_INTERPOLATE` | 1 | Interpolate doubled output; zero duplicates samples. |
| `NICKEL_PCM8` | 1 | Enable unsigned 8-bit PWM-oriented read wrapper; uses 32-byte temporary buffer. |
| `NICKEL_TRACKS` | 10 | Maximum retained SMF tracks, 0..32; zero removes the MIDI reader/state. |
| `NICKEL_MIX_FRAMES` | 32 | Scratch chunk length, 1..1024; requires exactly four bytes per frame. |
| `NICKEL_DRUMS` | 1 | Include original PCM percussion samples; zero removes sample arrays. |
| `NICKEL_NRT` | 1 | Include NRT initialization and direct note commands. |
| `NICKEL_NRT_QUEUE` | 8 if NRT | Scheduled NRT event slots, 0..64. Zero retains direct NRT only. |
| `NICKEL_TONE_FIFO` | 32 | Mode FIFO for the optional legacy tone reader, 0..32. |
| `NICKEL_TONE_LIMIT` | 100000UL | Maximum interpreter operations per stream, for bounded decoding. |
| `NICKEL_VIBRATION` | 1 | Include optional original channel-16 vibration callback. |
| `NICKEL_GM_APPROX` | 0 | Enable approximate GM fallback and conventional note-off/sustain behavior. |
| `NICKEL_STD_TIMING` | GM mode | Fractional PPQN timing with scheduled tempo changes. |
| `NICKEL_GM_BEND` | GM mode | Enable fixed ±2-semitone pitch bend. |
| `NICKEL_FAST_MIX` | 1 | Select optimized narrow multiplication path. Zero uses generic wrapped multiply. |
| `NICKEL_MUL8` | 1 on AVR; 0 elsewhere | Explicit 8×8 partial products for 16×16 and 16×8 mixing. |
| `NICKEL_GAIN_MONO` | 13 | Internal gain right shift with one voice. |
| `NICKEL_GAIN_POLY` | 14 | Internal gain right shift with multiple voices. |
| `NICKEL_OUTPUT_SHIFT` | 15 | Final mixer scaling shift. |
| `NICKEL_BANK_HEADER` | `"nkrom.h"` | Optional replacement table header with matching internal descriptors. |

Custom sample rates, one-layer synthesis, gain, GM behavior or bank changes
are extensions, not original-phone bit-exact modes. Turning off 2x output at
20 kHz does preserve the original *internal* samples, as verified in the tests.
For rate selection, use the CPU's measured cycle budget divided by the chosen
rate, not a nominal MCU family speed. At 24 MHz the 20 kHz engine has 1200 CPU
clocks per internal sample, before I/O, sequencer and interrupt costs.

Recommended starting profiles (these are targets, not measured hardware
performance claims):

| Target | Build parameters |
|---|---|
| Fidelity/reference | Defaults, six voices, 20 kHz internal / 40 kHz PCM |
| AVR128DB28 | 6 voices, 2 layers, 20 kHz single-rate, `NICKEL_MUL8=1` |
| Conservative 8-bit MCU | 4 voices, 1 or 2 layers, 12–16 kHz, single-rate |
| Tiny MCU, live notes | 2 voices, 1 layer, 8 kHz, 8-frame mix, no SMF, percussion, NRT or vibration |
| More capable 32-bit MCU | 6–16 voices, 2 layers, 20 kHz, GM approximate mode if desired |

Use `tools/profiles.sh` for the tested host configurations. Use a separate
`BUILD` directory for each configuration; the Makefile also detects flag changes.

## MIDI / NRT / storage

`NickelSource` is a random-access byte reader with 32-bit offsets. Use
`nickel_midi_open_memory` for a contiguous readable array or `nickel_midi_open` with
a callback for external SPI flash, far program memory or a file abstraction.
The open routine scans the track structure and events to validate the input;
no entire track needs to be copied into RAM. Provide a small external read
cache for slow media. The data must remain valid and unchanged while open.
The ROM arrays themselves use `NICKEL_ROM`, `NICKEL_ROM_BYTE`, and `NICKEL_ROM_COPY`;
on AVR these default to near program-memory storage and reads (`PROGMEM`).
All three macros can be overridden together on other Harvard architectures.

Standard timing mode supports SMF format 0 and 1, PPQN 1..2047, first-event
silence, variable-length metadata and tempo changes. It carries fractional
sample timing using 32-bit arithmetic. It rejects tempos/divisions that would
require fewer than one internal frame or at least 50 ms per MIDI tick. It is
not a general-purpose exhaustive SMF implementation. The native mode preserves
the fixed integer tick behavior and original alternating half-buffer padding;
SMPTE and format 2 are unsupported. Standard-mode MIDI uses `nickel_render` (or
`nickel_render_u8`) rather than the fixed-size native half/tick APIs.

For NRT use `nickel_nrt_init`, `nickel_nrt_on`, `nickel_nrt_off`, or the optional
`nickel_nrt_queue_on` / `nickel_nrt_queue_off` scheduled commands. The native queue
inserts the intervening note-off like the reconstructed original; timestamps
are control ticks (1 ms at 20 kHz). It is not a full parser for every proprietary
Nokia ringtone container. `nickel_note_hz` also accepts an explicit frequency.

## Validation and provenance

Run `make check` for C89 unit tests, 13 byte-for-byte firmware PCM comparisons,
all 36 resource hashes, five MIDI renders, 31 legacy tone decode/preview tests,
63 original-interpreter route/profile trace comparisons, 31 factory MCU-path PCM length/hash comparisons,
20 synthetic bytecode streams, 86 reserved-byte checks, and six additional MCU PCM comparisons.
No external research archive or firmware is required for archived comparisons.
Use `sh tools/profiles.sh` for five build profiles. See [validation](docs/VALIDATION.md)
and [reverse engineering](docs/REVERSE_ENGINEERING.md) for reproduction using a
locally supplied, SHA-256-checked decoded MCU image. The ARM interpreter is a host
research tool only; it is never linked to the library.

## Factory ringtones

The [ringtones](ringtones/README.md) directory contains all 36 named records
recovered from one RM-4 v8.11 PPM: five MIDI and 31 legacy tone streams.
The optional C89 `nktone.h` / `nktone.c` reader reconstructs the command dispatch, including the previously unused
mode FIFO, gain countdown, slot configuration and DSP request commands.
It reproduces the firmware-traced note schedule. `make tone-render`
builds a schedule dumper and preview player:

```sh
make tone-render
build/toneplay --schedule "ringtones/Monophonic/Do-mi-so.tone"
make tone-pcm-render
build-mcu/toneplay --mcu "ringtones/Monophonic/Do-mi-so.tone" > tone.s16le
ffplay -f s16le -ar 40000 -ac 1 tone.s16le
```

All 31 legacy tone schedules match both original routing configurations.
The new `--mcu` mode matches **all 31 original MCU-path PCM outputs** under
the modeled clock and mailbox, before external gain and analog/DSP output.
The no-option renderer remains the smaller immediate-note preview. Original
UTF-16BE names were freshly verified against the decoded PPM. See
[MCU PCM verification](docs/MCU_TONE_PCM.md), [PPM name extraction](docs/PPM_NAMES.md)
and [tone interpreter analysis](docs/TONE_FORMAT.md).

The extended interpreter has synthetic tests for all 256 opcode values:
154 note-dispatch values, 16 structural/control opcodes and 86 reserved
values. The 20 valid synthetic streams produced 545 exact event comparisons,
and six normal MCU-path synthetic streams produced 253,600 matching PCM
samples. Run `make tone-ext-check` for the archived comparison or see
[TONE_FORMAT.md](docs/TONE_FORMAT.md) for fresh original execution commands,
mode FIFO usage, DSP event handling and the intentionally bounded behavior.
This covers command classification and tested single-slot behavior, not
physical DSP audio or every possible handset service state.

## Source and Git layout

All `.c` and `.h` basenames fit DOS 8.3. Other names remain descriptive. The
static library is `libnick.a`. The `.github/workflows/ci.yml` workflow runs
host tests on pushes and pull requests. No build products or original MCU image
are tracked. The [NOTICE](NOTICE.md) explains third-party assets and publication
rights; a Git-ready project does not imply a redistributable license.
