/* Derived from Nokia RM-4 v8.11 reconstruction; standalone audio core. */
#include "nkpriv.h"
/* Interpret an unsigned word as a two's-complement signed value without implementation-defined casts. */
long nickel_signed(nickel_u32 x)
{
    return x >= NICKEL_U32(0x80000000) ? (long)(x - NICKEL_U32(0x80000000)) - 2147483647L - 1L : (long)x;
}
/* Truncate signed division toward zero on C89 implementations with differing negative-division rules. */
long nickel_div(long a, long b)
{
    unsigned long x, y, q;
    if (!b) return 0;
    x = a < 0 ? 0UL - (unsigned long)a : (unsigned long)a;
    y = b < 0 ? 0UL - (unsigned long)b : (unsigned long)b;
    q = x / y;
    if ((a < 0) != (b < 0)) return q ? -1L - (long)(q - 1UL) : 0;
    if (q > (unsigned long)LONG_MAX) return LONG_MIN;
    return (long)q;
}
static const nickel_u32 pitch_lut[12] NICKEL_ROM = {0x082c0000UL, 0x08a86594UL, 0x092c30cbUL, 0x09b7d23fUL, 0x0a4bc13cUL, 0x0ae87c27UL, 0x0b8e88e6UL, 0x0c3e755aUL, 0x0cf8d7ceUL, 0x0dbe4f83UL, 0x0e8f852eUL, 0x0f6d2b8dUL};
/* Expand the twelve-entry chromatic pitch table using octave shifts. */
static nickel_u32 nickel_freq(unsigned int key)
{
    nickel_u32 x;
    if (key > 127U) return 0;
    NICKEL_ROM_COPY(&x, pitch_lut + key % 12U, sizeof(x));
    return x >> (24U - key / 12U);
}
typedef struct RomWave {
    const unsigned char *data;
    unsigned int period, count, mode;
} RomWave;
typedef struct RomArt {
    nickel_i16 attack, decay;
    nickel_u32 sustain;
    nickel_i16 release;
} RomArt;
typedef struct RomInstrument {
    unsigned char wave[2];
    RomArt art[2];
    unsigned char key;
    signed char transpose;
    nickel_i16 detune;
} RomInstrument;
#ifndef NICKEL_BANK_HEADER
#define NICKEL_BANK_HEADER "nkrom.h"
#endif
#include NICKEL_BANK_HEADER
/* 010765ee: linear ramp in tick units, signed 16-bit count. */
static void ramp(NickelLayer *l, nickel_i16 ms, nickel_u32 from, nickel_u32 to, nickel_u16 spu)
{
    long t = nickel_div(nickel_signed((nickel_u32)ms * ((nickel_u32)NICKEL_RATE)), 1000L);
    t = (long)NICKEL_S16(nickel_div(t, spu));
    if (!t)
        t = 1;
    l->ticks = (nickel_u16)t;
    l->value = from;
    l->fraction = 0;
    l->delta = (nickel_u32)nickel_div(nickel_signed((to - from) << 14), t);
}
/* 01076626: linear attack/decay/release, no DLS curved stages. */
static nickel_u32 nickel_envelope(NickelLayer *l, nickel_u16 spu)
{
    nickel_u32 sum, k;
    long t;
    if (!l->state)
        return l->value;
    if (NICKEL_S16(l->ticks) > 0 && !(l->state & 2U) && (l->state & 16U)) {
        sum = l->delta + l->fraction;
        if (nickel_signed(sum) >= 16384L || nickel_signed(sum) <= -16384L) {
            k = (nickel_u32)nickel_sar(sum, 14) + (sum >> 31);
            l->value += k;
            sum -= k << 14;
        }
        l->fraction = sum;
        l->ticks--;
    } else
        switch (l->state) {
            case 1:
                if (l->attack) {
                    ramp(l, l->attack, 0, l->peak, spu);
                    l->state = 17U;
                    if (l->decay)
                        l->ticks--;
                    break;
                }
            /* fall through */
            case 17:
                l->value = l->peak;
            /* fall through */
            case 4:
                if (l->decay) {
                    ramp(l, l->decay, l->peak, l->sustain, spu);
                    l->state = 20U;
                    break;
                }
            /* fall through */
            case 20:
            case 2:
                l->value = l->sustain;
                l->state = 18U;
                break;
            case 8:
                if (l->release) {
                    t = nickel_div(nickel_signed((nickel_u32)l->release * l->value),
                                    nickel_signed(l->peak));
                    ramp(l, NICKEL_S16(t), l->value, 0, spu);
                    l->state = 24U;
                    break;
                }
            /* fall through */
            case 24:
                l->value = 0;
                break;
            case 18:
                break;
            default:
                return l->value;
        }
    if (!l->value && !(l->state & 1U))
        l->state = 0;
    return l->value;
}
static void release_layer(NickelLayer *l, nickel_u16 spu)
{
    if (l->state == 1U)
        nickel_envelope(l, spu);
    l->state = l->value ? 8U : 0U;
}
/* 01076770: pitch product split around the 20kHz divisor before period scaling. */
static nickel_u32 nickel_step(unsigned int period, nickel_u16 hz, nickel_i16 detune)
{
    nickel_u32 prod = (nickel_u32)hz * (nickel_u32)(16384L + detune),
            q = (nickel_u32)nickel_div(nickel_signed(prod), (long)NICKEL_RATE);
    return q * (nickel_u32)period +
           ((prod - q * ((nickel_u32)NICKEL_RATE)) * (nickel_u32)period + (nickel_u32)(NICKEL_RATE / 2UL)) / ((nickel_u32)NICKEL_RATE);
}
/* Mode-specific kernels: gain and descriptor loaded once per chunk, not per sample.
 * All products accumulate modulo 2^32, as in the firmware. */
#if NICKEL_FAST_MIX && NICKEL_MUL8
/* Explicit 8x8 partial products: avoids a generic 32x32 multiply on 8-bit
 * MCUs. All intermediate 16-bit products are unsigned and bounded. */
static nickel_u32 mul16(nickel_u16 a, nickel_u16 b)
{
    nickel_u16 a0 = (unsigned char)a, a1 = a >> 8;
    nickel_u16 b0 = (unsigned char)b, b1 = b >> 8;
    nickel_u16 p0 = a0*b0, p1 = a1*b0, p2 = a0*b1, p3 = a1*b1;
    return (nickel_u32)p0 + (((nickel_u32)p1 + p2) << 8) + ((nickel_u32)p3 << 16);
}
static nickel_u32 mul8(nickel_u16 a, unsigned char b)
{
    nickel_u16 p0 = (nickel_u16)(unsigned char)a * (nickel_u16)b;
    nickel_u16 p1 = (a >> 8) * (nickel_u16)b;
    return (nickel_u32)p0 + ((nickel_u32)p1 << 8);
}
#endif
static nickel_u32 mul_wave(nickel_u32 gain, nickel_i16 sample)
{
#if NICKEL_FAST_MIX && NICKEL_MUL8
    if (gain <= 65535U) {
        nickel_u32 v = mul16((nickel_u16)gain, (nickel_u16)sample);
        return sample < 0 ? v - (gain << 16) : v;
    }
#elif NICKEL_FAST_MIX
    if (gain <= 32767U)
        return (nickel_u32)((nickel_i32)(nickel_i16)gain * (nickel_i32)sample);
#endif
    return gain * (nickel_u32)(nickel_i32)sample;
}
static nickel_u32 mul_sample(nickel_u32 gain, unsigned char sample)
{
#if NICKEL_FAST_MIX && NICKEL_MUL8
    if (gain <= 65535U) {
        nickel_u32 v = mul8((nickel_u16)gain, sample);
        return sample >= 128U ? v - (gain << 8) : v;
    }
#endif
    return mul_wave(gain, (nickel_i16)(sample < 128U ? (int)sample : (int)sample - 256));
}
static void nickel_mix_layer(NickelLayer *l, nickel_u32 *mix, unsigned int n)
{
    RomWave w;
    unsigned int i, j;
    nickel_u32 p, g, v, end, step;
    nickel_i16 sample;
    if (!l->state || !l->wave || l->wave >= sizeof(romwaves) / sizeof(romwaves[0]))
        return;
    NICKEL_ROM_COPY(&w, romwaves + l->wave, sizeof(w));
    p = l->phase;
    step = l->step;
    g = l->gain;
    end = (nickel_u32)w.period << 14;
    if (w.mode == 4U) {
        unsigned int shift = l->wave == 7U ? 8U : 7U;
        for (i = 0; i < n; i++) {
            if ((p >> 14) >= w.count) {
                l->value = l->state = 0;
                break;
            }
            j = NICKEL_ROM_BYTE(w.data + (unsigned int)(p >> 14));
            mix[i] += mul_sample(g, (unsigned char)j) << shift;
            p += step;
        }
    } else if (w.mode == 2U) {
        g = (g << 14) - g;
        for (i = 0; i < n; i++) {
            mix[i] += p & NICKEL_U32(0x40000) ? 0U - g : g;
            p += step;
        }
    } else {
        unsigned int count = w.count, double_count = 2U * w.count;
        unsigned int offset;
        int negative;
        if (w.mode == 3U)
            g = (nickel_u32)nickel_sar(g + 1U, 1);
        for (i = 0; i < n; i++) {
            if (p >= end)
                p -= end;
#if NICKEL_RATE != 20000UL
            if (p >= end)
                p %= end;
#endif
            if ((p >> 14) >= (nickel_u32)double_count * 2U) {
                l->state = 0;
                break;
            }
            j = (unsigned int)(p >> 14);
            negative = j >= double_count;
            if (negative)
                j -= double_count;
            offset = 0;
            if (j >= count) {
                j = double_count - 1U - j;
                if (w.mode == 3U)
                    offset = 16384U;
            }
            if (j >= count) {
                l->state = 0;
                break;
            }
            sample = NICKEL_S16(((nickel_u16)NICKEL_ROM_BYTE(w.data + 2U*j) << 8) | NICKEL_ROM_BYTE(w.data + 2U*j + 1U));
            v = mul_wave(g, sample) + (offset ? (g << 14) : 0U);
            mix[i] += negative ? 0U - v : v;
            p += step;
        }
    }
    l->phase = p;
}
/* A voice remains occupied until all of its enabled layers have finished. */
static int voice_active(const NickelVoice *v)
{
    unsigned int j;
    for (j = 0; j < NICKEL_LAYERS; ++j)
        if (v->layer[j].state)
            return 1;
    return 0;
}
#if NICKEL_GM_BEND
/* Two semitones in either direction, five Q14 ratios and linear interpolation.
 * Split product to avoid overflow of a full 32-bit phase step times Q14. */
static const nickel_u16 bend_ratio[5] NICKEL_ROM = {14596U,15464U,16384U,17358U,18390U};
static nickel_u32 bend_step(nickel_u32 step, nickel_u16 bend)
{
    nickel_u16 low, high, pos = (nickel_u16)(bend >> 12);
    nickel_u32 ratio;
    if (bend == 8192U) return step;
    NICKEL_ROM_COPY(&low,bend_ratio+pos,sizeof(low));
    NICKEL_ROM_COPY(&high,bend_ratio+pos+1U,sizeof(high));
    ratio = low + (((nickel_u32)(high-low) * (bend & 4095U)) >> 12);
    return (step >> 14) * ratio + (((step & 16383U) * ratio) >> 14);
}
#endif
/* Translate a MIDI channel event into ROM instruments, voice allocation, envelopes and oscillator state. Explicit NRT frequencies bypass ordinary MIDI pitch calculation. */
void nickel_event_part(Nickel *p, unsigned int part, unsigned char status, unsigned char a,
                       unsigned char b, nickel_u16 explicit_hz)
{
    unsigned int c = status & 15U, k = status & 240U, i, j, slot = 0, ins, key = a;
    NickelVoice *v;
    NickelLayer *l;
    RomInstrument data;
    const RomInstrument *r = &data;
    nickel_u32 age = ~NICKEL_U32(0);
    nickel_u16 hz;
    long note;
#if NICKEL_GM_APPROX
    if (k == 144U && !b)
        k = 128U;
#endif
#if NICKEL_GM_BEND
    if (k == 224U) {
        p->bend[c] = (nickel_u16)(((nickel_u16)b << 7) | a);
        for (i = 0; i < p->voices; ++i) {
            v = &p->voice[i];
            if (v->channel != c) continue;
            for (j = 0; j < NICKEL_LAYERS; ++j)
                if (v->layer[j].state)
                    v->layer[j].step = bend_step(v->layer[j].base_step,p->bend[c]);
        }
        return;
    }
#endif
    if (k == 192U) {
        p->program[c] = a;
        return;
    }
    if (k == 176U) {
        if (a == 1U)
            p->rpn = 3U;
        else if (a == 100U)
            p->rpn = b;
        else if (a == 101U)
            p->rpn = (nickel_u16)(p->rpn | ((nickel_u16)b << 8));
        if (a == 7U)
            p->volume[c] = (nickel_u16)((nickel_u16)b << 7);
        if (a == 64U) {
#if NICKEL_GM_APPROX
            b = (unsigned char)(b >= 64U);
#endif
            p->sustain[c] = b;
            if (!b)
                for (i = 0; i < p->voices; i++) {
                    v = &p->voice[i];
#if NICKEL_GM_APPROX
                    if (v->channel == c && !v->held)
#else
                    if (v->channel == c && (v->layer[0].state & 6U))
#endif
                        for (j = 0; j < NICKEL_LAYERS; j++)
                            #if NICKEL_GM_APPROX
                            if (v->layer[j].state && !(v->layer[j].state & 8U))
#endif
                                release_layer(&v->layer[j], p->samples_per_unit);
                }
        }
#if NICKEL_GM_APPROX
        if (a == 120U || a == 123U)
            for (i = 0; i < p->voices; i++) {
                v = &p->voice[i];
                if (v->channel != c || (a == 123U && !v->held))
                    continue;
                v->held = 0;
                for (j = 0; j < NICKEL_LAYERS; j++)
                    if (a == 120U)
                        v->layer[j].state = 0;
                    else if (v->layer[j].state && !p->sustain[c])
                        release_layer(&v->layer[j], p->samples_per_unit);
            }
#endif
        return;
    }
    /* 0107614e and 0107621c call the original notification veneer. */
#if !NICKEL_GM_APPROX
    if (c == 15U && (k == 128U || k == 144U)) {
#if NICKEL_VIBRATION
        if (p->vibration)
            p->vibration(p->vibration_user, k == 144U);
#endif
        return;
    }
#endif
    if (k == 128U) {
#if !NICKEL_GM_APPROX
        if (p->sustain[c])
            return;
#endif
        for (i = 0; i < p->voices; i++) {
            v = &p->voice[i];
#if NICKEL_GM_APPROX
            if (v->channel == c && v->key == a && v->held) {
                v->held = 0;
                if (p->sustain[c])
                    break;
#else
            if (v->channel == c && (a == 0U || v->key == a) && (v->layer[0].state & 7U)) {
#endif
                for (j = 0; j < NICKEL_LAYERS; j++)
                    release_layer(&v->layer[j], p->samples_per_unit);
                break;
            }
        }
        return;
    }
    if (k != 144U)
        return;
#if NICKEL_GM_APPROX && !NICKEL_DRUMS
    if (c == 9U) return;
#endif
    for (i = 0; i < p->voices; i++) {
        v = &p->voice[i];
        if (!voice_active(v)) {
            slot = i;
            break;
        }
        if (v->age < age) {
            slot = i;
            age = v->age;
        }
    }
    v = &p->voice[slot];
    memset(v, 0, sizeof(*v));
    v->age = p->clock;
    v->channel = (unsigned char)c;
    v->volume_part = p->part[part].volume ? (unsigned char)part : 255U;
    if (c == 9U) {
#if NICKEL_DRUMS
#if NICKEL_GM_APPROX
        ins = a >= 35U && a < 35U + sizeof(romdrum) ? NICKEL_ROM_BYTE(romdrum + a - 35U) : 0U;
        if (ins < 7U)
            ins = a < 40U ? 7U : (a < 47U ? 8U : 12U);
#else
        if (a < 35U || a >= 35U + sizeof(romdrum))
            return;
        ins = NICKEL_ROM_BYTE(romdrum + a - 35U);
        if (ins <= 7U)
            return;
#endif
#else
        return;
#endif
    } else {
        ins = p->part[part].instrument ? p->part[part].instrument - 1U : NICKEL_ROM_BYTE(rommap + p->program[c]);
#if NICKEL_GM_APPROX
        if (ins >= 14U)
            ins = 0;
#endif
        if (ins >= 14U)
            return;
#if !NICKEL_DRUMS
        if (ins >= 7U)
            return;
#endif
    }
    NICKEL_ROM_COPY(&data, romins + ins, sizeof(data));
    if (ins >= 7U && r->key)
        key = r->key;
#if NICKEL_GM_APPROX
    v->key = a;
    v->held = 1;
#else
    v->key = (unsigned char)key;
#endif
    note = (long)r->transpose + p->part[part].transpose;
    if (note > 127L)
        note -= 256L;
    else if (note < -128L)
        note += 256L;
    note += key;
    if (!explicit_hz && (note < 0L || note > 127L))
        return;
    hz = explicit_hz ? explicit_hz : (nickel_u16)nickel_freq((unsigned int)note);
    for (j = 0; j < NICKEL_LAYERS; j++) {
        l = &v->layer[j];
        l->wave = r->wave[j];
        if (!l->wave)
            continue;
        l->attack = r->art[j].attack;
        l->decay = r->art[j].decay;
        l->release = r->art[j].release;
        l->peak = (nickel_u32)b << 5;
        l->sustain = (nickel_u32)nickel_sar(r->art[j].sustain * l->peak, 14);
        l->state = 1U;
        l->shift =
            (unsigned char)(p->voices == 1U ? NICKEL_GAIN_MONO : NICKEL_GAIN_POLY);
        if (!j && (NICKEL_LAYERS == 1 || !r->wave[1]))
            l->shift--;
        {
            RomWave w;
            NICKEL_ROM_COPY(&w, romwaves + l->wave, sizeof(w));
            l->step = nickel_step(w.period, hz, j ? 0 : r->detune);
#if NICKEL_GM_BEND
            l->base_step = l->step;
            l->step = bend_step(l->base_step,p->bend[c]);
#endif
        }
    }
}
/* Install an optional per-track instrument/volume/transpose override at a control boundary. */
int nickel_set_part(Nickel *p, unsigned int part, const NickelPart *config)
{
    if (!p || !p->mode || p->failed || !config || part >= NICKEL_PARTS || p->tick_left || config->instrument > 14U)
        return 0;
    p->part[part] = *config;
    return 1;
}

int nickel_voices_active(const Nickel *p)
{
    unsigned int i;
    for (i = 0; i < p->voices; ++i)
        if (voice_active(&p->voice[i])) return 1;
    return 0;
}
/* Update each active layer once per control tick, regardless of the size of the PCM chunks. */
void nickel_begin_tick(Nickel *p)
{
    unsigned int i, j;
    NickelVoice *v;
    NickelLayer *l;
    nickel_u32 prod;
    p->clock++;
    for (i = 0; i < p->voices; ++i) {
        v = &p->voice[i];
        for (j = 0; j < NICKEL_LAYERS; ++j) {
            l = &v->layer[j];
            if (!l->state) continue;
            prod = nickel_envelope(l, p->samples_per_unit) * (nickel_u32)(v->volume_part < NICKEL_PARTS ? p->part[v->volume_part].volume : p->volume[v->channel]);
            l->gain = NICKEL_SAR_BITS(prod, l->shift);
        }
    }
}
/* Accumulate a bounded chunk, clip using the native asymmetric limits, then optionally interpolate pairs. */
void nickel_mix_chunk(Nickel *p, nickel_i16 *out, unsigned int n)
{
    unsigned int i, j;
    long x;
    memset(p->mix, 0, n * sizeof(p->mix[0]));
    for (i = 0; i < p->voices; ++i)
        for (j = 0; j < NICKEL_LAYERS; ++j)
            nickel_mix_layer(&p->voice[i].layer[j], p->mix, n);
    for (i = 0; i < n; ++i) {
        x = nickel_sar(p->mix[i], NICKEL_OUTPUT_SHIFT);
        if (x > 16383L) x = 16383L;
        if (x < -16384L) x = -16384L;
#if NICKEL_OUTPUT_2X
#if NICKEL_INTERPOLATE
        *out++ = (nickel_i16)nickel_sar((nickel_u32)((long)p->previous + x), 1);
#else
        *out++ = (nickel_i16)x;
#endif
#endif
        *out++ = (nickel_i16)x;
        p->previous = (nickel_i16)x;
    }
}
