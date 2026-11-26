#ifndef NICKEL_TONE_H
#define NICKEL_TONE_H
#include "nickel.h"

/* Bounded reader for the RM-4 legacy PPM command stream. The scheduler
 * returns original note IDs and nominal timestamps, independent of the
 * ARM/DSP audio route. Hardware control commands are returned to the caller.
 * No allocation, firmware image or platform clock is required. */
#define NICKEL_TONE_LIMIT 100000UL
#define NICKEL_TONE_CONTROL 1
#define NICKEL_TONE_NOTE 2
#define NICKEL_TONE_REST 3
#define NICKEL_TONE_UNIT 5UL

typedef struct NickelToneEvent {
    unsigned char kind;   /* CONTROL, NOTE or REST */
    unsigned char opcode; /* Original command byte. */
    unsigned char value;  /* Duration units or raw control operand. */
    unsigned char gain;    /* Discrete firmware gain state (0..9), not PCM gain. */
    unsigned char tone_id; /* Scaled firmware NRT ID for note/rest. */
    nickel_u32 timestamp; /* Nominal firmware audio timestamp. */
    nickel_u32 duration;  /* Nominal timestamp increment (5 * value). */
} NickelToneEvent;

typedef struct NickelTone {
    NickelSource source;
    nickel_u32 cursor, budget, repeat_start, timestamp;
    nickel_u32 gain_due;
    unsigned char remaining, in_repeat, passes, scale, done, failed;
    unsigned char gain, gain_target, ramp_seen, ramp_pending;
} NickelTone;

/* Default: one pass, original pitch scale (10). Source must remain valid. */
int nickel_tone_open(NickelTone *, const NickelSource *);
/* Finite pass count 1..255; scale 1..10. Zero/unbounded repeat counts are
 * intentionally rejected in this safe offline reader. */
int nickel_tone_open_ex(NickelTone *, const NickelSource *, unsigned int passes,
                        unsigned int scale);
/* Select the target gain (0..9) before consuming the first event. */
int nickel_tone_set_gain(NickelTone *, unsigned int);
/* 1: event, 0: finished, -1: malformed/unsupported input or budget exhausted.
 * The original has a single repeat counter, not a nested repeat stack. */
int nickel_tone_next(NickelTone *, NickelToneEvent *);
#endif
