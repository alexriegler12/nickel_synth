# Verification report

## Scope

The standalone implementation was built from the recovered parent
`Nokia_S30_Audio_Research_Repository.zip` source, particularly
`src/midi/s30_rm4_rom_synth.c`, `s30_rm4_rom_tables.h`, the early track reader,
shared frequency and arithmetic routines, and the original NRT queue.
The original binary was not freshly re-executed during this extraction.
The reference comparisons use the existing independent original-firmware
captures archived by that research project.

| Configuration | Result |
|---|---|
| Native 6 voices, 2 layers, 20/40 kHz | 13/13, 3,779,376 PCM words exact |
| Native plus explicit 8×8 partial products | 13/13, 3,779,376 PCM words exact |
| 20 kHz output without interpolation, partial products | 13/13, 1,889,688 internal words exact |
| GM approximate 16 kHz | Host control, variable tempo, pitch bend, parser and streaming tests pass |
| 8 kHz tiny live-only | Host control and chunk invariance tests pass |
| AVR ABI/object build | Compiles native, single-rate and tiny profiles; LPM flash section check |
| GM approximate AddressSanitizer / UBSan | Host tests and Just Jazzy render pass |

The 13 references are nine complete native MIDI fixtures, three part
instrument/volume/transpose overrides, and one scheduled NRT native wrapper.
`Nugget.mid` is not counted because its original reference is incomplete.
The mono comparison selects the second word of each interpolated pair from
the original 40 kHz capture. Tests compare output length and every byte;
SHA-256 hashes in the logs identify the actual results.

This confirms the refactoring and arithmetic changes against tested material,
not mathematical equivalence for all MIDI inputs, all configurations or
all targets. Only the default fidelity mode and the explicit single-rate
internal-output variation are covered by original PCM parity tests.

## Optimizations

The original mixer repeatedly fetched waveform gain and selected waveform
mode inside the inner sample loop. nickel_synth splits the kernels by mode and
hoists the descriptor, gain, sample count, phase increment, sign/scale
constants and square amplitude outside the loop. It replaces division-based
arithmetic right shifts with defined logical shifts and sign filling, uses
narrow signed multiplication where possible, and provides explicit 8×8
partial products for 8-bit CPUs. The percussion path uses two partial products
rather than four; larger gains retain the generic multiply fallback. All
products preserve modulo-2^32 accumulation and the original final saturation.
Only one envelope update occurs per synthesis tick regardless of streaming
chunk size. The original complete tick accumulation buffer is replaced by
small caller-owned state (`4*NICKEL_MIX_FRAMES` bytes).

Host CPU bench: the same six dual-layer sustained notes and 2,000,000
internal samples were run three times with old and new implementations using
GCC `-O2`, no I/O inside the timed loop. The checksum matched every run. See
`HOST_BENCHMARK.txt` for raw values. The observed median elapsed CPU time was
148849 us for the parent and 129816 us for the standalone library (~1.15x
speedup on this host). This is not an AVR speed estimate. The AVR-specific
partial-product and flash paths need hardware or instruction-emulator timing.

## Reproduction

```
./tools/profiles.sh
./tools/avrchck.sh
python3 tools/verify.py /path/to/Nokia_S30_Audio
python3 tools/verify.py /path/to/Nokia_S30_Audio --build bmul8
python3 tools/verify.py /path/to/Nokia_S30_Audio --build bmono --mono
```

The reference script consumes retained original PCM files and fixtures from
the parent research archive. No dependency on that archive exists in the
library. A standalone synthetic SMF and live/NRT tests are in `tests/test.c`.
The host benchmark is reproducible with `make bench`, then
`build/bench`; the optional parent baseline source is in
`tools/oldbench.c` and requires the previous RM-4 source tree.

## Remaining limitations

No actual AVR128DB28 program link, flash, playback, cycle count or hardware
PCM verification was performed. GM mode is a small approximation using the
original fixed set of sounds; not all GM controllers, bank selection, pan,
channel pressure, modulation, SysEx or full SP-MIDI priority semantics are
implemented. Standard timing handles common SMF format 0/1 PPQN files and
rejects unsupported extreme ticks, rather than claiming unrestricted SMF
conformance. NRT supports direct and scheduled commands, not every original
ringtone container. Custom configurations can change timing or sound and must
be verified separately.

## Standalone Git-ready revision

The instructions above describe the historical extraction. The current tree
also contains its own compressed original reference captures, fixtures and
manifest. Run `make check` without the parent project; run
`python3 tools/check_firmware.py --firmware MCU.bin` to regenerate original
captures. `FRESH_ORACLE.txt` records the two freshly executed cases. All 13
archived comparisons passed in the default, MUL8 and native single-rate
profiles. `RELEASE_TESTS.txt` lists all 36 asset tests, including 31 legacy
tone expansions and preview renders. The legacy tone reader now matches original interpreter event traces for all
31 resources in two route profiles, plus a two-pass pitch-scale probe. Its
preview PCM is not part of the 13 bit-exact PCM reference comparisons. `Nugget.mid` remains an incomplete oracle.

## Original monophonic command interpreter

Fresh execution and archived replay both passed 63 route/profile cases, 6,686
note/rest comparisons and 8,086 schedule-row comparisons. The original traces
contain 1,210,069 executed instructions. The two route profiles differ in audio
backend; the note schedules are identical. These results validate nominal
sequencing, raw control operands and discrete gain under a virtual timer model,
not the handset/DSP PCM. Run `python3 tools/check_tone_oracle.py --firmware MCU.bin`
for fresh verification. See `TONE_FORMAT.md` and `TONE_TESTS.txt`.

## Full MCU-path monophonic PCM and PPM names

Fresh original instruction execution matched 31/31 complete monophonic PCM
streams (11,470,400 samples) under the modeled clock and mailbox at the
pre-peripheral digital PCM boundary. The original decoded PPM supplied all
36 names and payloads, checked exactly. `make check` now also checks the
31 independent archived original PCM hashes and lengths. Run
`make tone-pcm-render fast-oracle` and
`python3 tools/check_tone_pcm.py --build build-mcu --firmware MCU.bin --fast build/fastthumb.so --jobs 4`
for fresh byte-for-byte comparisons. See `MCU_TONE_PCM.md` and `PPM_NAMES.md`.
The historical preview-only limitations above still apply to no-option
preview rendering, the DSP alternative and physical handset outputs.


## Extended monophonic bytecode coverage

The original jump table and default branch are fully classified. Fresh
execution of 20 synthetic command streams yielded 545 exact portable
interface records (83,405 original instructions); all 86 reserved opcode
values terminate original playback and are rejected by the bounded port.
The note opcode sweep covers all 154 dispatch values at scales 1, 3 and 10.
Six additional MCU-path PCM cases passed byte-for-byte (253,600 samples).
`make check` replays the archived independent references. See
`TONE_FORMAT.md` and `EXTENDED_TESTS.txt` for commands and detailed scope.
The factory 31/31 and previous 13/13 PCM references still pass. This does
not imply that every original OS service, unsupported input or DSP waveform
has been reconstructed.
