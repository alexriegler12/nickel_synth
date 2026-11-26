#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
for profile in full db28 tiny; do
    case $profile in
        full) config='';;
        db28) config='-DNICKEL_OUTPUT_2X=0 -DNICKEL_MIX_FRAMES=32';;
        tiny) config='-DNICKEL_TRACKS=0 -DNICKEL_VOICES=2 -DNICKEL_LAYERS=1 -DNICKEL_RATE=8000UL -DNICKEL_DRUMS=0 -DNICKEL_OUTPUT_2X=0 -DNICKEL_GM_APPROX=1 -DNICKEL_VIBRATION=0 -DNICKEL_NRT=0 -DNICKEL_MIX_FRAMES=8 -DNICKEL_GM_BEND=0 -DNICKEL_PCM8=0';;
    esac
    out="avr-$profile"
    mkdir -p "$out"
    for src in src/nksynth.c src/nkcodec.c src/nkmidi.c tools/avrcheck/sizechk.c; do
        # shellcheck disable=SC2086
        clang --target=avr -mmcu=atmega128 -Os -std=c89 -pedantic-errors -Wall -Wextra -Werror -ffreestanding -fno-builtin -Iinclude -Itools/avrcheck -include tools/avrcheck/flash.h $config -c "$src" -o "$out/$(basename "$src" .c).o"
    done
    echo "=== AVR object-only: $profile ==="
    llvm-objdump -h "$out/nksynth.o" "$out/nkcodec.o" "$out/nkmidi.o" | grep -E 'file format|\.text|\.progmem|\.data|\.bss'
    llvm-objdump -t "$out/sizechk.o" | grep 'nickel_.*_bytes'
done
