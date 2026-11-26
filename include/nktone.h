#ifndef NICKEL_TONE_H
#define NICKEL_TONE_H
#include "nickel.h"

/* Optional reader for the legacy PPM tone-command format. This is separate
 * from the firmware-confirmed NRT note-ID interface in nickel.h. It preserves
 * control commands rather than pretending their analog semantics are known.
 * The decoder expands finite repeat blocks and reads through NickelSource,
 * so it needs neither allocation nor a RAM copy of a ringtone. */
#define NICKEL_TONE_DEPTH 4
#define NICKEL_TONE_LIMIT 100000UL
#define NICKEL_TONE_CONTROL 1
#define NICKEL_TONE_NOTE 2
#define NICKEL_TONE_REST 3

typedef struct NickelToneEvent {
    unsigned char kind;   /* CONTROL, NOTE or REST */
    unsigned char opcode; /* Original byte, even for notes. */
    unsigned char value;  /* Duration units for notes/rests; control operand. */
} NickelToneEvent;

typedef struct NickelToneLoop {
    nickel_u32 start;
    unsigned char remaining;
} NickelToneLoop;

typedef struct NickelTone {
    NickelSource source;
    nickel_u32 cursor, budget;
    NickelToneLoop loop[NICKEL_TONE_DEPTH];
    unsigned char depth, done, failed;
} NickelTone;

/* Accepts only the observed RM-4 header 00 02 FC 09. Source must stay valid.
 * Returns 1 on initialization, 0 on invalid input. */
int nickel_tone_open(NickelTone *, const NickelSource *);
/* Returns 1 for an event, 0 at the final 07 0B marker, -1 on invalid data.
 * A fixed instruction budget bounds expansion of malformed nested loops. */
int nickel_tone_next(NickelTone *, NickelToneEvent *);
#endif
