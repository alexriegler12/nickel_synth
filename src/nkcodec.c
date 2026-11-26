/* Direct RM-4 audio-task interface: initialization, track setup, rendering,
 * completion and NRT commands. No later codec registry or DLS dependency. */
#include "nkpriv.h"
int nickel_voices_active(const Nickel *p);
#if NICKEL_NRT_QUEUE > 0
static void nrt_clear(NickelNrtEvent *e)
{
    memset(e,0,sizeof(*e)); e->channel = 255U;
}
/* Dispatch timestamped tone events before synthesis. Retire completed queue records in native order. */
static void nrt_dispatch(Nickel *p)
{
    unsigned int i, shift = 0;
    NickelNrtEvent *e;
    for (i = 0; i < NICKEL_NRT_QUEUE; ++i) {
        e = &p->nrt_queue[i];
        if (e->channel == 255U || e->tick > p->clock) continue;
        nickel_event_part(p,0,e->status,e->key,e->velocity,e->hz);
        if (e->status == 0x80U) shift = i + 1U;
        e->channel = 255U;
    }
    if (shift) {
        for (i = 0; i < NICKEL_NRT_QUEUE - shift; ++i) p->nrt_queue[i] = p->nrt_queue[i+shift];
        for (; i < NICKEL_NRT_QUEUE; ++i) nrt_clear(&p->nrt_queue[i]);
    }
}
#endif

static int initialized(const Nickel *p)
{
    return p && p->mode && p->samples_per_unit && p->voices && !p->failed;
}
/* Reset runtime controls and voices without changing immutable configuration or the input source. */
static void reset_state(Nickel *p)
{
    unsigned int i;
#if NICKEL_VIBRATION
    if (p->vibration) p->vibration(p->vibration_user, 0);
#endif
    memset(p->voice, 0, sizeof(p->voice));
    memset(p->program, 0, sizeof(p->program));
    memset(p->sustain, 0, sizeof(p->sustain));
    for (i = 0; i < 16U; ++i) {
        p->volume[i] = 8192U;
#if NICKEL_GM_BEND
        p->bend[i] = 8192U;
#endif
    }
    p->clock = 0;
    p->previous = 0;
    p->rpn = p->tick_left = p->half_left = 0;
    p->half_index = p->failed = 0;
#if NICKEL_NRT_QUEUE > 0
    for (i = 0; i < NICKEL_NRT_QUEUE; ++i) nrt_clear(&p->nrt_queue[i]);
#endif
}
/* Initialize caller-owned state; a zero voice limit selects the compile-time maximum. */
int nickel_live_init(Nickel *p, unsigned int voices, unsigned int tick_frames)
{
    if (!p || !tick_frames || tick_frames > NICKEL_RATE / 20UL) return 0;
    if (!voices) voices = NICKEL_VOICES;
    if (voices > NICKEL_VOICES) return 0;
    memset(p, 0, sizeof(*p));
    p->voices = (unsigned char)voices;
    p->samples_per_unit = (nickel_u16)tick_frames;
    p->block_units = (nickel_u16)((NICKEL_RATE / 10UL) / tick_frames);
    p->tempo = 500000UL;
    p->mode = NICKEL_MODE_LIVE;
    reset_state(p);
    return 1;
}
void nickel_set_vibration(Nickel *p, NickelVibration cb, void *user)
{
#if NICKEL_VIBRATION
    if (initialized(p)) {
        if (p->vibration) p->vibration(p->vibration_user, 0);
        p->vibration = cb;
        p->vibration_user = user;
    }
#else
    (void)p; (void)cb; (void)user;
#endif
}
void nickel_stop(Nickel *p)
{
    if (!p || !p->mode) return;
    reset_state(p);
    p->mode = 0;
}
/* Accept a complete decoded MIDI channel message only between control ticks. */
int nickel_event(Nickel *p, unsigned char status, unsigned char a, unsigned char b)
{
    if (!initialized(p) || p->tick_left || status < 0x80U || status >= 0xf0U || a > 127U || b > 127U) return 0;
    if ((status & 0xf0U) == 0x90U && b == 0U) status = (unsigned char)(0x80U | (status & 15U));
    nickel_event_part(p, 0, status, a, b, 0);
    return 1;
}
/* Check pending input, active releases, and partial buffers, not merely note count. */
int nickel_idle(const Nickel *p)
{
#if NICKEL_TRACKS > 0 || NICKEL_NRT_QUEUE > 0
    unsigned int i;
#endif
    if (!initialized(p)) return 1;
#if NICKEL_TRACKS > 0
    if (p->mode == NICKEL_MODE_MIDI)
        for (i = 0; i < p->tracks; ++i)
            if (!p->track[i].ended) return 0;
#endif
#if NICKEL_NRT_QUEUE > 0
    if (p->mode == NICKEL_MODE_NRT)
        for (i = 0; i < NICKEL_NRT_QUEUE; ++i)
            if (p->nrt_queue[i].channel != 255U) return 0;
#endif
    return !nickel_voices_active(p) && !p->tick_left && !p->half_left;
}
int nickel_rewind(Nickel *p)
{
#if NICKEL_TRACKS > 0
    unsigned int i;
#endif
    if (!p || !p->mode || !p->samples_per_unit) return 0;
    reset_state(p);
#if NICKEL_TRACKS > 0
    if (p->mode == NICKEL_MODE_MIDI) {
#if NICKEL_STD_TIMING
        p->time_frac = 0;
        if (!nickel_set_tempo(p,500000UL)) return 0;
#endif
        for (i = 0; i < p->tracks; ++i) {
            nickel_track_reset(&p->track[i]);
            if (nickel_track_next(p, &p->track[i]) < 0) {
                p->failed = 1;
                return 0;
            }
        }
    }
#endif
    if (p->mode == NICKEL_MODE_NRT) p->volume[0] = 16256U;
    return 1;
}
/* Advance the sequencer and envelope state at a tick boundary before producing samples. */
static int begin(Nickel *p)
{
#if NICKEL_TRACKS > 0
    unsigned int i;
    NickelTrack *t;
    if (p->mode == NICKEL_MODE_MIDI) {
#if NICKEL_STD_TIMING
        if (nickel_idle(p)) return 0;
#else
        if (!p->half_left) {
            if (nickel_idle(p)) return 0;
            p->half_left = p->half_index ? p->block_units - p->block_units / 2U : p->block_units / 2U;
            p->half_index ^= 1U;
        }
#endif
        for (i = 0; i < p->tracks; ++i) {
            t = &p->track[i];
            while (!t->ended && t->tick <= p->clock) {
#if NICKEL_STD_TIMING
                if (t->status == 255U) {
                    if (t->a == 0x51U && !nickel_set_tempo(p,t->event_tempo)) { p->failed = 1; return -1; }
                } else
#endif
                    nickel_event_part(p, i, t->status, t->a, t->b, 0);
                if (nickel_track_next(p, t) < 0) { p->failed = 1; return -1; }
            }
        }
#if NICKEL_GM_APPROX
        for (i = 0; i < p->tracks; ++i)
            if (!p->track[i].ended) break;
        if (i == p->tracks) {
            for (i = 0; i < 16U; ++i) {
                if (p->sustain[i]) nickel_event_part(p, 0, (unsigned char)(0xb0U + i), 64, 0, 0);
                nickel_event_part(p, 0, (unsigned char)(0xb0U + i), 123, 0, 0);
            }
        }
#endif
    }
#endif

#if NICKEL_NRT_QUEUE > 0
    if (p->mode == NICKEL_MODE_NRT) nrt_dispatch(p);
#endif
    nickel_begin_tick(p);
    p->tick_left = p->samples_per_unit;
#if NICKEL_TRACKS > 0 && NICKEL_STD_TIMING
    if (p->mode == NICKEL_MODE_MIDI) {
        p->tick_left = p->time_base;
        p->time_frac += p->time_rem;
        if (p->time_frac >= p->time_den) { p->time_frac -= p->time_den; ++p->tick_left; }
    }
#endif
    return 1;
}
/* Generate as many complete output units as fit; preserve tick state across partial reads. */
long nickel_render(Nickel *p, nickel_i16 *out, unsigned int cap)
{
    unsigned int n, count = 0, available = cap / (1U + NICKEL_OUTPUT_2X);
    int rc;
    if (!initialized(p) || !out || !available || cap > 32767U) return -1;
    while (available) {
        if (!p->tick_left) {
            rc = begin(p);
            if (rc < 0) return -1;
            if (!rc) break;
        }
        n = p->tick_left;
        if (n > NICKEL_MIX_FRAMES) n = NICKEL_MIX_FRAMES;
        if (n > available) n = available;
        nickel_mix_chunk(p, out + count, n);
        count += n * (1U + NICKEL_OUTPUT_2X);
        p->tick_left -= (nickel_u16)n;
        available -= n;
        if (!p->tick_left && p->half_left) --p->half_left;
    }
    return (long)count;
}
#if NICKEL_PCM8
long nickel_render_u8(Nickel *p, unsigned char *out, unsigned int cap)
{
    nickel_i16 pcm[16];
    unsigned int n, i, done = 0;
    long got;
    if (!out || cap < 1U + NICKEL_OUTPUT_2X || cap > 32767U) return -1;
    cap -= cap % (1U + NICKEL_OUTPUT_2X);
    while (done < cap) {
        n = cap - done;
        if (n > 16U) n = 16U;
        got = nickel_render(p,pcm,n);
        if (got < 0) return -1;
        if (!got) break;
        for (i=0;i<(unsigned int)got;++i)
            out[done++] = (unsigned char)(((nickel_u16)((long)pcm[i]+16384L)) >> 7);
    }
    return (long)done;
}
#endif
/* Render a single remaining control tick with explicit destination capacity. */
long nickel_render_tick(Nickel *p, nickel_i16 *out, unsigned int cap)
{
    unsigned int n;
    if (!initialized(p)) return -1;
#if NICKEL_STD_TIMING
    if (p->mode == NICKEL_MODE_MIDI) return -1;
#endif
    n = (p->tick_left ? p->tick_left : p->samples_per_unit) * (1U + NICKEL_OUTPUT_2X);
    if (cap < n) return -1;
    return nickel_render(p, out, n);
}
unsigned long nickel_half_words(const Nickel *p)
{
#if NICKEL_STD_TIMING
    if (p && p->mode == NICKEL_MODE_MIDI) return 0;
#endif
    return initialized(p) ? (unsigned long)p->samples_per_unit * ((p->block_units + 1U) / 2U) * (1U + NICKEL_OUTPUT_2X) : 0;
}
/* Compatibility path for the alternating original firmware half-buffer sizes. */
long nickel_render_half(Nickel *p, nickel_i16 *out, unsigned int cap)
{
    unsigned long n, units;
    if (!initialized(p) || p->tick_left || p->half_left || !out) return -1;
    if (!nickel_half_words(p) || cap < nickel_half_words(p)) return -1;
    units = p->half_index ? p->block_units - p->block_units / 2U : p->block_units / 2U;
    n = units * p->samples_per_unit * (1U + NICKEL_OUTPUT_2X);
    if (p->mode != NICKEL_MODE_MIDI) p->half_index ^= 1U;
    return nickel_render(p, out, (unsigned int)n);
}
#if NICKEL_NRT
static const nickel_u16 tones[105] NICKEL_ROM = {
    0,900,900,900,1100,700,1000,1400,1200,800,1400,1200,800,1000,1750,
    1500,1850,1000,1600,1800,523,659,1047,1319,2093,2637,2600,600,800,800,
    1000,1300,1790,1400,1550,1100,1790,900,1035,900,1035,1035,900,1035,1000,
    1000,440,466,494,523,554,587,622,659,698,740,784,831,880,932,
    988,1047,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976,2093,2217,
    2349,2489,2637,2794,2960,3136,3322,3520,3729,3951,4186,4435,4699,970,1460,
    2420,2370,2400,2430,2460,2490,2520,2550,2590,900,425,950,1400,1800,1750
};
/* Set the original monophonic wrapper defaults: ROM instrument 7 and native channel gain. */
int nickel_nrt_init(Nickel *p, unsigned int voices)
{
    if (!nickel_live_init(p, voices ? voices : 1U, (unsigned int)(NICKEL_RATE / 1000UL))) return 0;
    p->mode = NICKEL_MODE_NRT;
    p->part[0].instrument = 7U;
    p->volume[0] = 16256U;
    return 1;
}
int nickel_note_hz(Nickel *p, unsigned char key, nickel_u16 hz, unsigned char vel)
{
    if (!initialized(p) || p->tick_left || key > 127U || vel > 127U || hz == 0U) return 0;
    nickel_event_part(p, 0, vel ? 0x90U : 0x80U, key, vel, hz);
    return 1;
}
int nickel_nrt_on(Nickel *p, unsigned char tone)
{
    nickel_u16 hz;
    if (tone >= 105U) return 0;
    NICKEL_ROM_COPY(&hz, tones + tone, sizeof(hz));
    return nickel_note_hz(p, tone, hz, 127);
}
int nickel_nrt_off(Nickel *p)
{
    unsigned int i;
    if (!initialized(p) || p->tick_left) return 0;
    for (i = 0; i < p->voices; ++i)
        if (p->voice[i].channel == 0U)
            nickel_event_part(p, 0, 0x80U, p->voice[i].key, 0, 0);
    return 1;
}
#if NICKEL_NRT_QUEUE > 0
/* Append a note command and insert the native preceding note-off when changing tone IDs. */
int nickel_nrt_queue_on(Nickel *p, unsigned char tone, nickel_u32 tick)
{
    unsigned int i;
    nickel_u16 hz;
    NickelNrtEvent *q, *e;
    if (!initialized(p) || p->mode != NICKEL_MODE_NRT || tick < p->clock || tone >= 105U) return 0;
    NICKEL_ROM_COPY(&hz, tones + tone, sizeof(hz));
    q = p->nrt_queue;
    for (i = 0; i < NICKEL_NRT_QUEUE; ++i)
        if (q[i].channel == 255U && !q[i].status) break;
    if (i == NICKEL_NRT_QUEUE || (i && tick < q[i-1U].tick)) return 0;
    if (i && q[i-1U].status == 0x90U) {
        if (q[i-1U].key == tone && q[i-1U].hz == hz) return 1;
        if (i + 1U >= NICKEL_NRT_QUEUE) return 0;
        q[i] = q[i-1U];
        q[i].status = 0x80U; q[i].channel = 0;
        q[i].tick = tick > q[i-1U].tick ? tick - 1U : tick;
        ++i;
    }
    e = &q[i];
    e->tick = tick; e->key = tone; e->hz = hz; e->velocity = 127U;
    e->status = 0x90U; e->channel = 0;
    return 1;
}
/* Close the first outstanding queued note without exceeding the caller-configured queue. */
int nickel_nrt_queue_off(Nickel *p, nickel_u32 tick)
{
    unsigned int i;
    NickelNrtEvent *q;
    if (!initialized(p) || p->mode != NICKEL_MODE_NRT || tick < p->clock) return 0;
    q = p->nrt_queue;
    for (i = 0; i + 1U < NICKEL_NRT_QUEUE; ++i) {
        if (q[i].channel == 255U && q[i].status != 0x90U) return 0;
        if (q[i].status == 0x90U && q[i+1U].status != 0x80U) {
            if (tick < q[i].tick || q[i+1U].status) return 0;
            q[i+1U] = q[i]; q[i+1U].tick = tick;
            q[i+1U].status = 0x80U; q[i+1U].channel = 0;
            return 1;
        }
    }
    return 0;
}
#endif

#endif
