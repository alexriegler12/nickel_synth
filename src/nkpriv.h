#ifndef NICKEL_INTERNAL_H
#define NICKEL_INTERNAL_H
#include "nickel.h"
#include <string.h>
#define NICKEL_MODE_LIVE 1U
#define NICKEL_MODE_MIDI 2U
#define NICKEL_MODE_NRT 3U
/* Exact two's-complement interpretation without signed overflow or shifts. */
long nickel_signed(nickel_u32 x);
#define NICKEL_SAR_BITS(x,n) ((x) & NICKEL_U32(0x80000000) ? ~(~(x) >> (n)) : (x) >> (n))
#define nickel_sar(x,n) nickel_signed(NICKEL_SAR_BITS((nickel_u32)(x),(n)))
long nickel_div(long, long);
void nickel_event_part(Nickel *, unsigned int, unsigned char, unsigned char, unsigned char, nickel_u16);
void nickel_begin_tick(Nickel *);
void nickel_mix_chunk(Nickel *, nickel_i16 *, unsigned int);
#if NICKEL_TRACKS > 0
int nickel_track_next(Nickel *, NickelTrack *);
void nickel_track_reset(NickelTrack *);
#if NICKEL_STD_TIMING
int nickel_set_tempo(Nickel *, nickel_u32);
#endif
#endif
#endif
