# Reverse engineering and reproducibility

## Scope and input identity

The target is the Nokia 2300 RM-4 v8.11 decoded big-endian ARMv4T MCU, flash
base `0x01000000`, SHA-256
`088476777bd8ca582ab5d92b252cf18fae6557bd7001dfe533f983ac0432d15d`.
The original named ringtone records come from a different image, the PPM with
SHA-256 `03ecee1fe6ffd21152bfb451b5a468063ee869032f54974ac24c458430b807fa`.
These are decoded images, not original flash update containers. The earlier
research used a DCT4 transformation with key 0x1B85. Neither full image is shipped.

## Reconstruction method

1. Identify Thumb functions and ROM literal references in the decoded MCU.
   Distinguish the ROM instrument engine from the later DLS architecture.
2. Recover typed wave descriptors and instrument records from big-endian bytes.
   `research/extract_2300_rom.py MCU.bin` emits the original logical tables;
   the shipped header adapts these to configurable flash storage.
3. Reconstruct the arithmetic semantically, not as a register machine. Preserve
   integer wrap, the signed division convention, tick-based linear envelopes,
   phase increments, voice allocation and output clipping/interpolation.
4. Execute the original constructor, sequencer and renderer in the bounded
   ARMv4T interpreter (`research/arm7.py`). Only allocation/free are modeled;
   the synthesis instructions themselves execute. The harness is not a complete
   phone emulator and does not model analog DAC/speaker behavior.
5. Compare complete numerical PCM streams against the native C89 port. Keep
   failed original-parser cases visible rather than silently counting them as passes.
6. Refactor the public interface for caller-owned storage and scale CPU/RAM.
   Revalidate the optimized multiplication and single-rate output separately.

| Firmware address | Role |
|---|---|
| `01075EBA` | Constructor |
| `01075FEC` | MIDI initialization |
| `0107638C` | Render half-buffer |
| `0107641E` | Completion |
| `01076464`, `010764AA`, `01076560` | NRT setup/on/off |
| `010765EE`, `01076626` | Envelope ramp and update |
| `01076770` | Phase increment |
| `0115DD2C`, `0116059C` | Wave and instrument records |
| `0117649C` | NRT frequency table |

## Original execution

```sh
make render nrt-render
python3 tools/check_firmware.py --firmware /path/to/decoded-mcu.bin --case 2300-nrt
python3 tools/check_firmware.py --firmware /path/to/decoded-mcu.bin
python3 research/check_ppm.py /path/to/decoded-ppm.bin
```

The full instruction-level suite may be slow. The first command with firmware
checks the original NRT note-ID wrapper, not the PPM command interpreter.
For this revision two fresh executions (part override and NRT) were compared
against archived PCM and the native library. See `FRESH_ORACLE.txt`.
The PPM checker has now been rerun using the original RM-4 flash archive:
all 36 original records, including names and payloads, match. See `PPM_NAMES.md`.

## Monophonic command interpreter (follow-up)

The original `01081E70` command loop was identified by its jump table and the
`00 02 FC 09` factory tone header. Its caller and 28-byte slot layout were
recovered, then the original routine was executed with real PPM payloads using
`research/tone_oracle.py` and the existing ARM interpreter. The initializer,
outer-pass setter, command dispatcher, route classifier, and gain timer handler
run as original instructions. Observers capture the actual register arguments
and timestamps; only OS timer dispatch and peripheral/audio outputs are modeled.
The original is never called by the runtime library. This independently disproved
the old 8-unit timing assumption and verified integer pitch scaling and repeat
semantics. The portable C reader was changed only after capturing the original
traces. Both original routing configurations and all 31 recovered tone streams
are covered; see `TONE_FORMAT.md` for addresses, assumptions and remaining gaps.

## End-to-end MCU-path follow-up

The original audio wrapper, mailbox message layout, NRT task dispatcher,
persistent task descriptor, scheduling offset and PCM renderer were connected
in the original instruction oracle. All 31 named monophonic ringtones match
portable PCM in the modeled pre-peripheral MCU path. See `MCU_TONE_PCM.md` for
exact addresses, tests, emulator acceleration and remaining boundaries.


## Unused command dispatch

The halfword jump table at `01081EA0` maps 00–10 into interpreter handlers;
03 aliases the general note branch, and 0C aliases the skip handler. The
default branch uses a signed difference from 40; AA substitutes slot mode.
We classified all remaining byte values using this branch, then executed
synthetic probes in the verification CPU. Observers at actual handler
instruction addresses record configuration bytes, gain after update, FIFO
mode changes, waits and DSP request arguments. FIFO input is inserted by
calling original routine `01081E14`, not by reimplementing queue pop. The
new `tools/check_tone_extended.py` compares those independently generated
rows against a C89 host driver; `tools/check_tone_extra_pcm.py` adds the
normal-ARM synthetic PCM comparisons. No observer computes the note IDs,
gain progression or mode transitions on behalf of the original firmware.
See `TONE_FORMAT.md` for the opcode matrix and bounded-port differences.
