# AVR integration and benchmarking

The AVR128DB28 has up to 24 MHz clock, 128 KiB flash, 16 KiB SRAM and a
10-bit DAC. See Microchip's AVR128DB28 product page and DS40002247 datasheet:
https://www.microchip.com/en-us/product/AVR128DB28
https://www.microchip.com/content/dam/mchp/documents/MCU08/ProductDocuments/DataSheets/AVR128DB28-32-48-64-DataSheet-DS40002247.pdf

The library's default AVR flash backend uses `PROGMEM`, `pgm_read_byte` and
`memcpy_P` for bank data, wave descriptors, note tables and NRT tables. These
are **near flash accesses**; verify in the link map that the complete bank
and its referenced arrays are below byte address 0x10000. Standard AVR linker
scripts normally place `.progmem*` early. For a larger firmware with far
flash placement, use a custom bank/flash backend rather than truncating an
address. Far MIDI inputs do not need near pointers: use the `NickelSource`
callback with a far address held in caller state (e.g. `pgm_read_byte_far`).

## Measured object footprints

Object-only Clang AVR builds used the ATmega128 target (16-bit int, 32-bit
long), explicit LPM instruction and `.progmem.data` storage. This measures
object-section sizes and data-model sizes, not linked DB28 executable size.
See `AVR_OBJECT_CHECK.txt` for exact section totals. For the full 6-voice,
10-track configuration, `sizeof(Nickel)` is 1198 bytes, including 128 bytes of
mix scratch and 80 bytes of optional NRT queue. For the tested tiny 2-voice,
1-layer live-only config with 8-frame scratch and no drum/NRT/vibration/bend
or 8-bit wrapper, it is 232 bytes. The full ROM-table sections total 8003
bytes; the tiny ROM-table section totals 836 bytes. Code, stack, input
storage, audio buffering and runtime helper sizes are additional. These
figures are not RAM usage on a measured physical board.

## DAC benchmark

```sh
cd examples/avrdb28
make
```

The default benchmark drives six two-layer sustained voices at 20 kHz. A
small foreground producer renders one millisecond at a time; TCB0 interrupts
send left-aligned 10-bit values to DAC0 on PD6 (use an amplifier or high
impedance load, not a speaker directly). TCB1 counts CPU clocks for a render
block. Probe PA2 with a scope to measure the render pulse. Inspect the
volatile counters with a debugger:

- `nickel_peak_cycles`: worst non-overflowed render measurement, including
  producer conversion and intervening DAC interrupts.
- `nickel_late_ticks`: render blocks exceeding 24000 clocks (one millisecond).
- `nickel_timer_overflows`: a measurement exceeded the 16-bit timer range.
- `nickel_underruns`: DAC ISR found the ring empty.
- `nickel_ticks`: completed control ticks (includes priming ticks).

A successful real-time test should exhibit no underruns or late blocks over
sustained playback, including note changes. The benchmark is a controlled
live chord, not a guarantee of worst-case SMF event density or every
instrument combination. Exercise real MIDI files in your application too.
For 12 or 16 kHz or fewer voices, override `CONFIG` in the make command
and rebuild cleanly. The example needs an exact integer timer divisor and
integral millisecond tick; the portable library itself has no such hardware
restriction.

**Status:** the installed Clang AVR backend does not recognize AVR128DB28,
no recent AVR-GCC/device pack or AVR simulator is installed, and a package
fetch was unavailable. The DB28 example is supplied as uncompiled board
source, not a validated HEX or a measured performance result. Its register
setup follows the Microchip DB datasheet and TCB/DAC application guidance.
