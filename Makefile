CC ?= cc
AR ?= ar
CFLAGS ?= -O2 -std=c89 -pedantic-errors -Wall -Wextra -Werror
CONFIG ?=
BUILD ?= build
INCLUDES = -Iinclude
SRC = src/nksynth.c src/nkcodec.c src/nkmidi.c src/nktone.c
OBJ = $(SRC:src/%.c=$(BUILD)/%.o)
HEADERS = $(wildcard include/*.h src/*.h)
.PHONY: all clean test FORCE render nrt-render
all: $(BUILD)/libnick.a
$(BUILD)/cfg.stp: FORCE
	@mkdir -p $(BUILD)
	@printf '%s\n' '$(CC)' '$(CFLAGS)' '$(CPPFLAGS)' '$(CONFIG)' > $(BUILD)/cfg.tmp
	@cmp -s $(BUILD)/cfg.tmp $@ && rm $(BUILD)/cfg.tmp || mv $(BUILD)/cfg.tmp $@
$(BUILD)/%.o: src/%.c $(HEADERS) $(BUILD)/cfg.stp
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) -c $< -o $@
$(BUILD)/libnick.a: $(OBJ)
	$(AR) rcs $@ $^
$(BUILD)/render: examples/render.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
$(BUILD)/test: tests/test.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
render: $(BUILD)/render
test: $(BUILD)/test
	$(BUILD)/test
clean:
	rm -rf $(BUILD)
$(BUILD)/nrtrend: examples/nrtrend.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
nrt-render: $(BUILD)/nrtrend
$(BUILD)/bench: examples/bench.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
bench: $(BUILD)/bench
.PHONY: bench

$(BUILD)/toneplay: examples/toneplay.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
.PHONY: tone-render check parity
tone-render: $(BUILD)/toneplay
parity: render nrt-render
	python3 tools/check_firmware.py --build $(BUILD)
check: test render nrt-render tone-render parity tone-pcm-check
	python3 tools/check_tones.py --build $(BUILD)
	python3 tools/check_tone_oracle.py --build $(BUILD)

# Exact monophonic reference profile uses the firmware's 64 queue records.
# Small-memory builds can retain their smaller configurable queue.
.PHONY: tone-pcm-check tone-pcm-render
tone-pcm-render:
	$(MAKE) BUILD=build-mcu CONFIG=-DNICKEL_NRT_QUEUE=64 tone-render
tone-pcm-check: tone-pcm-render
	python3 tools/check_tone_pcm.py --build build-mcu
	python3 tools/check_tone_extra_pcm.py --build build-mcu

.PHONY: fast-oracle
fast-oracle:
	mkdir -p build
	$(CC) -O3 -shared -fPIC research/fastthmb.c -o build/fastthumb.so

# Synthetic command coverage, including mode FIFO and DSP request boundaries.
$(BUILD)/toneext: tests/toneext.c $(BUILD)/libnick.a
	$(CC) $(INCLUDES) $(CPPFLAGS) $(CONFIG) $(CFLAGS) $^ -o $@
.PHONY: tone-ext-check
tone-ext-check: $(BUILD)/toneext
	python3 tools/check_tone_extended.py --build $(BUILD)
check: tone-ext-check
