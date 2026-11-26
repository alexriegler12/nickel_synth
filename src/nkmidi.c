#include "nkpriv.h"
#if NICKEL_TRACKS > 0
/* Bound every input byte access through the storage callback. */
static int byte_at(Nickel *p, nickel_u32 pos)
{
    int b;
    if (pos >= p->source.size) return -1;
    b = p->source.read(p->source.user, pos);
    return b >= 0 && b <= 255 ? b : -1;
}
static int be(Nickel *p, nickel_u32 pos, unsigned int n, nickel_u32 *v)
{
    int b;
    *v = 0;
    while (n--) {
        b = byte_at(p, pos++);
        if (b < 0) return 0;
        *v = (*v << 8) | (unsigned int)b;
    }
    return 1;
}
static int get(Nickel *p, NickelTrack *t)
{
    if (t->cursor >= t->end) return -1;
    return byte_at(p, t->cursor++);
}
/* Decode an SMF variable-length quantity, limited to its four-byte representation. */
static int vlq(Nickel *p, NickelTrack *t, nickel_u32 *v)
{
    unsigned int n;
    int b;
    *v = 0;
    for (n = 0; n < 4U; ++n) {
        b = get(p,t);
        if (b < 0) return 0;
        *v = (*v << 7) | (unsigned int)(b & 127);
        if (!(b & 128)) return 1;
    }
    return 0;
}
static int skip(NickelTrack *t, nickel_u32 n)
{
    if (n > t->end - t->cursor) return 0;
    t->cursor += n;
    return 1;
}
/* Restore the cursor and parser state without re-reading track headers. */
void nickel_track_reset(NickelTrack *t)
{
    t->cursor = t->begin;
#if NICKEL_STD_TIMING || NICKEL_GM_APPROX
    t->tick = t->initial_delta;
#else
    t->tick = 0;
#endif
    t->running = t->ended = t->need_delta = t->status = t->a = 0;
    t->prefix = 255U;
}
/* Read one track event, keeping running status and the native timing quirks separate from standard timing. */
int nickel_track_next(Nickel *p, NickelTrack *t)
{
    int s,k,m,a,b;
    nickel_u32 n;
    if (t->ended) return 0;
#if NICKEL_STD_TIMING
    if (t->status == 255U && t->a == 0x2fU) { t->ended = 1; return 0; }
#endif
    for (;;) {
        if (t->cursor == t->end) { t->ended = 1; return 0; }
        if (t->need_delta) {
            if (!vlq(p,t,&n) || n > ~NICKEL_U32(0) - t->tick) return -1;
            t->tick += n;
        }
        t->need_delta = 1;
        s = get(p,t);
        if (s < 0) return -1;
        if (s & 128) {
            if (s < 240) t->running = (unsigned char)s;
        } else {
            --t->cursor;
            s = t->running;
            if (s < 128 || s >= 240) return -1;
        }
        if (s == 255) {
            m = get(p,t);
            if (m < 0) return -1;
#if NICKEL_GM_APPROX || NICKEL_STD_TIMING
            if (!vlq(p,t,&n)) return -1;
#else
            a = get(p,t); if (a < 0) return -1; n = (unsigned int)a;
#endif
            if (n > t->end - t->cursor) return -1;
#if NICKEL_STD_TIMING
            if (m == 0x2f && n == 0) {
                t->status = 255U; t->a = 0x2fU; t->b = 0; return 1;
            }
            if (m == 0x51 && n == 3) {
                if (!be(p,t->cursor,3,&t->event_tempo) || !t->event_tempo) return -1;
                if (!skip(t,n)) return -1;
                t->status = 255U; t->a = 0x51U; t->b = 0; return 1;
            }
#else
            if (m == 0x2f && n == 0) { t->ended = 1; return 0; }
            if (m == 0x51 && n == 3 && !be(p,t->cursor,3,&p->tempo)) return -1;
#endif
            if (m == 0x20 && n == 1) {
                a = byte_at(p,t->cursor); if (a < 0) return -1;
                t->prefix = (unsigned char)(a & 15);
            }
            if (!skip(t,n)) return -1;
            continue;
        }
        if (s == 240 || s == 247) {
            if (!vlq(p,t,&n) || !skip(t,n)) return -1;
            continue;
        }
        if (s >= 240) return -1;
        k = s & 240;
        a = get(p,t);
        b = (k == 192 || k == 208) ? 0 : get(p,t);
        if (a < 0 || a > 127 || b < 0 || b > 127) return -1;
        if (k == 160 || k == 208) continue;
        if (k == 144) {
            if (t->prefix == 255U) t->prefix = (unsigned char)(s & 15);
            if (!b) s = 128 | (s & 15);
        }
        t->status = (unsigned char)s; t->a = (unsigned char)a; t->b = (unsigned char)b;
        return 1;
    }
}
#if NICKEL_STD_TIMING
/* Compute rate * tempo / (1e6 * PPQN) and its remainder without 64-bit
 * multiplication. Denominator <= 2.047e9, so doubling a remainder fits u32.
 * Fractional sample error is carried across ticks and tempo changes. */
/* Set integer and fractional timing terms without floating-point arithmetic. */
int nickel_set_tempo(Nickel *p, nickel_u32 tempo)
{
    nickel_u32 den, q = 0, r = 0, tq, tr, mask;
    if (!tempo || !p->division || p->division > 2047U) return 0;
    den = (nickel_u32)p->division * NICKEL_U32(1000000);
    tq = tempo / den; tr = tempo % den;
    for (mask = 32768U; mask; mask >>= 1) {
        q <<= 1; r <<= 1;
        if (r >= den) { r -= den; ++q; }
        if ((nickel_u32)NICKEL_RATE & mask) {
            q += tq; r += tr;
            if (r >= den) { r -= den; ++q; }
        }
    }
    if (!q || q >= NICKEL_RATE / 20UL) return 0;
    p->tempo = tempo; p->time_den = den; p->time_rem = r;
    p->time_base = (nickel_u16)q;
    p->samples_per_unit = (nickel_u16)(q + (r >= (den + 1U)/2U));
    return 1;
}
#endif
static int mem_byte(void *data, nickel_u32 offset)
{
    return ((const unsigned char *)data)[(size_t)offset];
}
int nickel_midi_open_memory(Nickel *p, const unsigned char *m, unsigned long bytes, unsigned int voices)
{
    NickelSource s;
    if (!m || bytes > (unsigned long)(size_t)-1 || bytes > 0xffffffffUL) return 0;
    s.read = mem_byte; s.user = (void *)m; s.size = (nickel_u32)bytes;
    return nickel_midi_open(p,&s,voices);
}
/* Validate the SMF header and track bounds, initialize playback and prime each track. */
int nickel_midi_open(Nickel *p, const NickelSource *source, unsigned int voices)
{
    NickelTrack t;
    nickel_u32 off, len, n, format, v;
    unsigned int i;
#if !NICKEL_STD_TIMING
    nickel_u32 hz;
    unsigned int spu;
#endif
    int rc, events;
    if (!p || !source || !source->read || source->size < 14U) return 0;
    if (!nickel_live_init(p, voices, (unsigned int)(NICKEL_RATE / 1000UL))) return 0;
    p->source = *source;
    if (!be(p,0,4,&v) || v != NICKEL_U32(0x4d546864) || !be(p,4,4,&len) || len != 6U ||
        !be(p,8,2,&format) || format > 1U || !be(p,10,2,&n) || !n ||
        !be(p,12,2,&v) || !v || v >= 32768U) goto fail;
    p->division = (nickel_u16)v;
    off = 14U;
    for (i = 0; (nickel_u32)i < n; ++i) {
        if (source->size - off < 8U || !be(p,off,4,&v) || v != NICKEL_U32(0x4d54726b) || !be(p,off+4U,4,&len)) goto fail;
        off += 8U;
        if (!len || len > source->size - off) goto fail;
        memset(&t,0,sizeof(t));
        t.cursor = off; t.end = off + len; t.prefix = 255U;
        if (!vlq(p,&t,&t.initial_delta)) goto fail;
        t.begin = t.cursor; t.tick = t.initial_delta;
        events = 0;
        while ((rc = nickel_track_next(p,&t)) > 0) events = 1;
        if (rc < 0) goto fail;
        if (events) {
            if (p->tracks == NICKEL_TRACKS) goto fail;
            p->track[p->tracks++] = t;
        }
        off += len;
        /* n is 16-bit. Avoid wrap on 16-bit-int targets at 65535. */
        if ((nickel_u32)i + 1U == n) break;
    }
#if NICKEL_STD_TIMING
    if (!nickel_set_tempo(p,500000UL)) goto fail;
    p->block_units = 0;
#else
    if (!p->tempo) goto fail;
    hz = ((nickel_u32)p->division * NICKEL_U32(1000000)) / p->tempo;
    if (!hz) goto fail;
    spu = (unsigned int)((NICKEL_RATE + (hz >> 1)) / hz);
    if (!spu || spu > NICKEL_RATE / 20UL) goto fail;
    p->samples_per_unit = (nickel_u16)spu;
    p->block_units = (nickel_u16)((NICKEL_RATE / 10UL) / spu);
#endif
    p->mode = NICKEL_MODE_MIDI;
    if (!nickel_rewind(p)) goto fail;
    return 1;
fail:
    p->mode = 0; p->failed = 1; return 0;
}
#else
int nickel_midi_open(Nickel *p, const NickelSource *s, unsigned int v) { (void)p; (void)s; (void)v; return 0; }
int nickel_midi_open_memory(Nickel *p, const unsigned char *m, unsigned long n, unsigned int v) { (void)p; (void)m; (void)n; (void)v; return 0; }
#endif
