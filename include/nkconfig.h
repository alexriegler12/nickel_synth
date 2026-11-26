#ifndef NICKEL_CONFIG_H
#define NICKEL_CONFIG_H
#include <limits.h>
#include <stddef.h>
#ifndef NICKEL_VOICES
#define NICKEL_VOICES 6
#endif
#ifndef NICKEL_TRACKS
#define NICKEL_TRACKS 10
#endif
#ifndef NICKEL_LAYERS
#define NICKEL_LAYERS 2
#endif
#ifndef NICKEL_MIX_FRAMES
#define NICKEL_MIX_FRAMES 32
#endif
#ifndef NICKEL_RATE
#define NICKEL_RATE 20000UL
#endif
#ifndef NICKEL_PCM8
#define NICKEL_PCM8 1
#endif
#ifndef NICKEL_OUTPUT_2X
#define NICKEL_OUTPUT_2X 1
#endif
#ifndef NICKEL_INTERPOLATE
#define NICKEL_INTERPOLATE 1
#endif
#ifndef NICKEL_GAIN_MONO
#define NICKEL_GAIN_MONO 13
#endif
#ifndef NICKEL_GAIN_POLY
#define NICKEL_GAIN_POLY 14
#endif
#ifndef NICKEL_OUTPUT_SHIFT
#define NICKEL_OUTPUT_SHIFT 15
#endif
#ifndef NICKEL_GM_APPROX
#define NICKEL_GM_APPROX 0
#endif
#ifndef NICKEL_STD_TIMING
#define NICKEL_STD_TIMING NICKEL_GM_APPROX
#endif
#ifndef NICKEL_GM_BEND
#define NICKEL_GM_BEND NICKEL_GM_APPROX
#endif
#if (NICKEL_STD_TIMING != 0 && NICKEL_STD_TIMING != 1) || (NICKEL_GM_BEND != 0 && NICKEL_GM_BEND != 1)
#error Invalid GM timing or bend switch
#endif
#ifndef NICKEL_VIBRATION
#define NICKEL_VIBRATION 1
#endif
#ifndef NICKEL_NRT
#define NICKEL_NRT 1
#endif
#ifndef NICKEL_NRT_QUEUE
#define NICKEL_NRT_QUEUE (NICKEL_NRT ? 8 : 0)
#endif
#if NICKEL_NRT_QUEUE < 0 || NICKEL_NRT_QUEUE > 64 || (!NICKEL_NRT && NICKEL_NRT_QUEUE)
#error Invalid NRT queue size
#endif
#ifndef NICKEL_FAST_MIX
#define NICKEL_FAST_MIX 1
#endif
#ifndef NICKEL_MUL8
#if defined(__AVR__)
#define NICKEL_MUL8 1
#else
#define NICKEL_MUL8 0
#endif
#endif
#ifndef NICKEL_DRUMS
#define NICKEL_DRUMS 1
#endif
#if NICKEL_VOICES < 1 || NICKEL_VOICES > 64 || NICKEL_TRACKS < 0 || NICKEL_TRACKS > 32 || NICKEL_LAYERS < 1 || NICKEL_LAYERS > 2 || NICKEL_MIX_FRAMES < 1 || NICKEL_MIX_FRAMES > 1024 || NICKEL_RATE < 8000 || NICKEL_RATE > 40000 || NICKEL_GAIN_MONO < 1 || NICKEL_GAIN_MONO > 30 || NICKEL_GAIN_POLY < 1 || NICKEL_GAIN_POLY > 30 || NICKEL_OUTPUT_SHIFT < 1 || NICKEL_OUTPUT_SHIFT > 30
#error Invalid RM4 configuration
#endif
#if (NICKEL_DRUMS != 0 && NICKEL_DRUMS != 1) || (NICKEL_NRT != 0 && NICKEL_NRT != 1) || (NICKEL_VIBRATION != 0 && NICKEL_VIBRATION != 1)
#error RM4 switches must be 0 or 1
#endif
#if (NICKEL_OUTPUT_2X != 0 && NICKEL_OUTPUT_2X != 1) || (NICKEL_INTERPOLATE != 0 && NICKEL_INTERPOLATE != 1) || (NICKEL_GM_APPROX != 0 && NICKEL_GM_APPROX != 1) || (NICKEL_FAST_MIX != 0 && NICKEL_FAST_MIX != 1)
#error RM4 switches must be 0 or 1
#endif
#if CHAR_BIT != 8 || USHRT_MAX != 65535U || SHRT_MAX != 32767
#error RM4 needs eight-bit bytes and 16-bit short
#endif
typedef unsigned short nickel_u16;
typedef signed short nickel_i16;
#if UINT_MAX == 4294967295UL && INT_MAX == 2147483647L
typedef unsigned int nickel_u32;
typedef signed int nickel_i32;
#elif ULONG_MAX == 4294967295UL && LONG_MAX == 2147483647L
typedef unsigned long nickel_u32;
typedef signed long nickel_i32;
#else
#error RM4 needs exact 32-bit int or long
#endif
#define NICKEL_U32(x) ((nickel_u32)(x##UL))
#define NICKEL_S16(x) ((nickel_i16)((long)(((unsigned long)(x) + 32768UL) & 65535UL) - 32768L))
#define NICKEL_OUTPUT_RATE (NICKEL_RATE * (1UL + NICKEL_OUTPUT_2X))
#define NICKEL_PARTS (NICKEL_TRACKS > 0 ? NICKEL_TRACKS : 1)
/* AVR-specific storage policy is isolated here. The generic library is C89. */
#if defined(__AVR__) && !defined(NICKEL_ROM)
#include <avr/pgmspace.h>
#define NICKEL_ROM PROGMEM
#define NICKEL_ROM_BYTE(p) pgm_read_byte(p)
#define NICKEL_ROM_COPY(d,s,n) memcpy_P((d),(s),(n))
#endif
#ifndef NICKEL_ROM
#define NICKEL_ROM
#define NICKEL_ROM_BYTE(p) (*(const unsigned char *)(p))
#define NICKEL_ROM_COPY(d,s,n) memcpy((d),(s),(n))
#endif
#endif
