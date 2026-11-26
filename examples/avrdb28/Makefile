# Recent avr-gcc and avr-libc with AVR128DB28 support required.
CC = avr-gcc
OBJCOPY = avr-objcopy
SIZE = avr-size
MCU ?= avr128db28
CONFIG ?= -DNICKEL_OUTPUT_2X=0 -DNICKEL_RATE=20000UL -DNICKEL_VOICES=6 -DNICKEL_TRACKS=0 -DNICKEL_NRT=0 -DNICKEL_VIBRATION=0
SRC = main.c ../../src/nksynth.c ../../src/nkcodec.c ../../src/nkmidi.c
CFLAGS ?= -Os -std=c89 -pedantic-errors -Wall -Wextra -Werror -flto -ffunction-sections -fdata-sections
all: bench.hex
bench.elf: $(SRC) $(wildcard ../../include/*.h ../../src/*.h)
	$(CC) -mmcu=$(MCU) $(CONFIG) $(CFLAGS) -I../../include $(SRC) -Wl,--gc-sections,-Map=bench.map -o $@
	$(SIZE) -C --mcu=$(MCU) $@
bench.hex: bench.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@
clean:
	rm -f bench.elf bench.hex bench.map
