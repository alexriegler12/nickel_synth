#ifndef NICKEL_TONE_H
#define NICKEL_TONE_H
#include "nickel.h"

/* Bounded reader for the RM-4 legacy PPM command stream. The scheduler
 * returns original note IDs and nominal timestamps, independent of the
 * ARM/DSP audio route. Hardware control commands are returned to the caller.
 * No allocation, firmware image or platform clock is required. */
#ifndef NICKEL_TONE_LIMIT
#define NICKEL_TONE_LIMIT 100000UL
#endif
#define NICKEL_TONE_CONTROL 1
#define NICKEL_TONE_NOTE 2
#define NICKEL_TONE_REST 3
#define NICKEL_TONE_WAIT 4
#define NICKEL_TONE_DSP 5
#ifndef NICKEL_TONE_FIFO
#define NICKEL_TONE_FIFO 32
#endif
#if NICKEL_TONE_FIFO < 0 || NICKEL_TONE_FIFO > 32
#error Invalid tone mode FIFO capacity
#endif
#define NICKEL_TONE_UNIT 5UL

typedef struct NickelToneEvent {
    unsigned char kind;   /* CONTROL, NOTE, REST, WAIT or DSP */
    unsigned char opcode; /* Original command byte. */
    unsigned char value;  /* Duration units or resolved control operand. */
    unsigned char gain;    /* Discrete gain state (0..9), not PCM gain. */
    unsigned char tone_id; /* Mapped firmware ID; >=105 is not MCU NRT. */
    nickel_u32 timestamp; /* Nominal firmware audio timestamp. */
    nickel_u32 duration;  /* Note increment, or DSP timer delay (no nominal advance). */
} NickelToneEvent;

typedef struct NickelTone {
    NickelSource source;
    nickel_u32 cursor, budget, repeat_start, timestamp;
    nickel_u32 gain_due;
    unsigned char remaining, in_repeat, passes, scale, done, failed;
    unsigned char gain, gain_target, ramp_seen, ramp_pending;
    unsigned char mode, global_flag, slot_config, slot_flags, step_count;
    /* Slot flags store the explicit command value, not hardware routing bits. */
    unsigned char fifo_count, started, zero_duration;
#if NICKEL_TONE_FIFO > 0
    unsigned char fifo[NICKEL_TONE_FIFO];
#endif
} NickelTone;

/* Default: one pass, original pitch scale (10). Source must remain valid. */
int nickel_tone_open(NickelTone *, const NickelSource *);
/* Finite pass count 1..255; scale 1..10. Zero/unbounded repeat counts are
 * intentionally rejected in this safe offline reader. */
int nickel_tone_open_ex(NickelTone *, const NickelSource *, unsigned int passes,
                        unsigned int scale);
/* Select original slot mode before reading events (default F1). */
int nickel_tone_set_mode(NickelTone *, unsigned int);
/* Supply a mode byte; 0D waits, 0E consumes and conditionally repeats. */
int nickel_tone_push_mode(NickelTone *, unsigned int);
/* Select the target gain (0..9) before consuming the first event. */
int nickel_tone_set_gain(NickelTone *, unsigned int);
/* 1: event (WAIT requires external mode), 0: finished, -1: malformed/unsupported input or budget exhausted.
 * The original has a single repeat counter, not a nested repeat stack. */
int nickel_tone_next(NickelTone *, NickelToneEvent *);
#endif
