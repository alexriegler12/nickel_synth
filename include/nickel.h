#ifndef NICKEL_H
#define NICKEL_H
#include "nkconfig.h"
/* All storage belongs to the caller. Do not mix builds with different macros. */
typedef int (*NickelReadByte)(void *user, nickel_u32 offset); /* 0..255 or -1 */
typedef void (*NickelVibration)(void *user, int on);
typedef struct NickelSource {
    NickelReadByte read;
    void *user;
    nickel_u32 size;
} NickelSource;
typedef struct NickelTrack {
    nickel_u32 begin, cursor, end, tick, initial_delta;
    unsigned char running, status, a, b, ended, prefix, need_delta;
#if NICKEL_STD_TIMING
    nickel_u32 event_tempo;
#endif
} NickelTrack;
typedef struct NickelLayer {
    nickel_u32 phase, step, gain, value, delta, sustain, peak, fraction;
#if NICKEL_GM_BEND
    nickel_u32 base_step;
#endif
    nickel_u16 ticks;
    unsigned char state, wave, shift;
    nickel_i16 attack, decay, release;
} NickelLayer;
typedef struct NickelVoice {
    NickelLayer layer[NICKEL_LAYERS];
    nickel_u32 age;
    unsigned char channel, key, volume_part;
#if NICKEL_GM_APPROX
    unsigned char held;
#endif
} NickelVoice;
typedef struct NickelPart {
    nickel_u16 volume; /* zero selects channel volume */
    unsigned char instrument; /* zero = GM mapping, 1..14 = ROM instrument */
    signed char transpose;
} NickelPart;
typedef struct NickelNrtEvent {
    nickel_u32 tick;
    nickel_u16 hz;
    unsigned char key, velocity, status, channel;
} NickelNrtEvent;
typedef struct Nickel {
#if NICKEL_TRACKS > 0
    NickelSource source;
    NickelTrack track[NICKEL_TRACKS];
#if NICKEL_STD_TIMING
    nickel_u32 time_den, time_rem, time_frac;
    nickel_u16 time_base;
#endif
#endif
    NickelPart part[NICKEL_PARTS];
    NickelVoice voice[NICKEL_VOICES];
    nickel_u16 volume[16], samples_per_unit, block_units, division, rpn;
#if NICKEL_GM_BEND
    nickel_u16 bend[16];
#endif
    unsigned char program[16], sustain[16], voices, tracks, half_index, failed, mode;
    nickel_u32 tempo, clock;
    nickel_u16 tick_left, half_left;
    nickel_u32 mix[NICKEL_MIX_FRAMES];
    nickel_i16 previous;
#if NICKEL_NRT_QUEUE > 0
    NickelNrtEvent nrt_queue[NICKEL_NRT_QUEUE];
#endif
#if NICKEL_VIBRATION
    NickelVibration vibration;
    void *vibration_user;
#endif
} Nickel;
/* Direct audio-task style interface, not the later Nokia descriptor ABI. */
int nickel_live_init(Nickel *, unsigned int voices, unsigned int tick_frames);
int nickel_midi_open(Nickel *, const NickelSource *, unsigned int voices);
int nickel_midi_open_memory(Nickel *, const unsigned char *, unsigned long, unsigned int voices);
int nickel_rewind(Nickel *);
int nickel_set_part(Nickel *, unsigned int, const NickelPart *);
int nickel_event(Nickel *, unsigned char status, unsigned char a, unsigned char b);
int nickel_idle(const Nickel *);
void nickel_stop(Nickel *);
void nickel_set_vibration(Nickel *, NickelVibration, void *);
/* Counts mono output samples (not bytes); returns -1 on error, 0 at MIDI EOF.
 * Capacity must be >= 1+NICKEL_OUTPUT_2X. Odd spare word is untouched. Live mode
 * always fills the requested capacity, including silence. Events/part changes
 * are accepted only at synthesis tick boundaries. */
long nickel_render(Nickel *, nickel_i16 *, unsigned int capacity);
#if NICKEL_PCM8
/* Unsigned 8-bit PCM (128 = silence), suitable for PWM. */
long nickel_render_u8(Nickel *, unsigned char *, unsigned int capacity);
#endif
long nickel_render_tick(Nickel *, nickel_i16 *, unsigned int capacity);
unsigned long nickel_half_words(const Nickel *);
long nickel_render_half(Nickel *, nickel_i16 *, unsigned int capacity);
#if NICKEL_NRT
int nickel_nrt_init(Nickel *, unsigned int voices);
int nickel_nrt_on(Nickel *, unsigned char tone);
int nickel_nrt_off(Nickel *);
int nickel_note_hz(Nickel *, unsigned char key, nickel_u16 hz, unsigned char velocity);
#if NICKEL_NRT_QUEUE > 0
/* Original-style timestamped NRT queue. Timestamp is a control tick (1 ms
 * for the original rate). Commands must be submitted chronologically. */
int nickel_nrt_queue_on(Nickel *, unsigned char tone, nickel_u32 tick);
int nickel_nrt_queue_off(Nickel *, nickel_u32 tick);
#endif
#endif
#endif
