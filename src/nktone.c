/* Portable reconstruction of the single-slot command interpreter at
 * RM-4 0x01081e70. Unlike the firmware, reject out-of-range reads and
 * reserved opcodes instead of executing arbitrary memory contents. */
#include "nktone.h"
#include <string.h>

static int tone_byte(NickelTone *tone)
{
    int value;
    if (tone->cursor >= tone->source.size)
        return -1;
    value = tone->source.read(tone->source.user, tone->cursor++);
    return value >= 0 && value <= 255 ? value : -1;
}

int nickel_tone_open_ex(NickelTone *tone, const NickelSource *source,
                        unsigned int passes, unsigned int scale)
{
    if (!tone || !source || !source->read || !passes || passes > 255U ||
        !scale || scale > 10U)
        return 0;
    memset(tone, 0, sizeof(*tone));
    tone->source = *source;
    tone->budget = NICKEL_TONE_LIMIT;
    tone->passes = (unsigned char)passes;
    tone->scale = (unsigned char)scale;
    tone->gain = tone->gain_target = 5;
    tone->mode = 0xf1;
    tone->slot_flags = 0xf8; /* Original slot 2 initial flags. */
    tone->slot_config = 0xff;
    tone->step_count = 0xff;
    return 1;
}

int nickel_tone_open(NickelTone *tone, const NickelSource *source)
{
    return nickel_tone_open_ex(tone, source, 1, 10);
}

int nickel_tone_set_gain(NickelTone *tone, unsigned int target)
{
    if (!tone || tone->started || tone->ramp_seen || target > 9U)
        return 0;
    tone->gain = tone->gain_target = (unsigned char)target;
    return 1;
}

int nickel_tone_set_mode(NickelTone *tone, unsigned int mode)
{
    if (!tone || tone->started || mode > 255U)
        return 0;
    tone->mode = (unsigned char)mode;
    return 1;
}

int nickel_tone_push_mode(NickelTone *tone, unsigned int mode)
{
#if NICKEL_TONE_FIFO > 0
    if (!tone || mode > 255U || tone->fifo_count == NICKEL_TONE_FIFO)
        return 0;
    tone->fifo[tone->fifo_count++] = (unsigned char)mode;
    return 1;
#else
    (void)tone;
    (void)mode;
    return 0;
#endif
}

/* The original 01081e14 FIFO is global; the portable reader owns one copy. */
static void pop_mode(NickelTone *tone)
{
#if NICKEL_TONE_FIFO > 0
    unsigned int i;
    tone->mode = tone->fifo[0];
    --tone->fifo_count;
    for (i = 0; i < tone->fifo_count; ++i)
        tone->fifo[i] = tone->fifo[i + 1U];
#else
    (void)tone;
#endif
}

/* Firmware timer 0x14 handler, 0x01082484. The virtual scheduler orders
 * gain timers before notes at equal timestamps. The target is a threshold,
 * not a clamp: a target of five advances from four to six. */
static void gain_advance(NickelTone *tone)
{
    while (tone->ramp_pending && tone->gain_due <= tone->timestamp) {
        if (tone->gain < tone->gain_target) {
            switch (tone->gain) {
            case 0: tone->gain = 2; break;
            case 2: tone->gain = 4; break;
            case 4: tone->gain = 6; break;
            case 6: tone->gain = 9; break;
            default: tone->gain = 0; break;
            }
        }
        tone->ramp_pending = tone->gain < tone->gain_target;
        tone->gain_due += 800UL * NICKEL_TONE_UNIT;
    }
}

int nickel_tone_next(NickelTone *tone, NickelToneEvent *event)
{
    int op, arg, delay, mapped;
    if (!tone || !event || tone->failed || !tone->source.read)
        return -1;
    if (tone->done)
        return 0;
    tone->started = 1;
    gain_advance(tone);
    while (tone->budget) {
        --tone->budget;
        op = tone_byte(tone);
        if (op < 0) break;
        event->opcode = (unsigned char)op;
        event->value = 0;
        event->tone_id = 0;
        event->gain = tone->gain;
        event->timestamp = tone->timestamp;
        event->duration = 0;
        event->kind = NICKEL_TONE_CONTROL;
        switch (op) {
        case 0x00: /* Both entries share the one-byte skip handler. */
        case 0x0c:
            continue;
        case 0x01: /* Slot +15; routing may also change bits in firmware. */
        case 0x02: /* Slot +16. Normal PPM header uses FC. */
            arg = tone_byte(tone);
            if (arg < 0) goto invalid;
            if (op == 1) {
                tone->slot_flags = event->value = (unsigned char)arg;
                return 1;
            }
            tone->slot_config = (unsigned char)arg;
            continue;
        case 0x04: /* DSP request; its timer does NOT update nominal time. */
            arg = tone_byte(tone);
            delay = tone_byte(tone);
            if (arg < 0 || delay < 0) goto invalid;
            event->kind = NICKEL_TONE_DSP;
            event->value = (unsigned char)(arg == 255 ? tone->mode : arg);
            event->duration = (nickel_u32)delay * NICKEL_TONE_UNIT;
            tone->zero_duration = (unsigned char)(delay == 0);
            return 1;
        case 0x05: /* Single finite loop, not a nesting stack. */
            arg = tone_byte(tone);
            if (arg <= 0 || arg == 255 || tone->in_repeat) goto invalid;
            tone->repeat_start = tone->cursor;
            tone->remaining = (unsigned char)arg;
            tone->in_repeat = 1;
            continue;
        case 0x06:
            if (!tone->in_repeat) goto invalid;
            if (--tone->remaining)
                tone->cursor = tone->repeat_start;
            else
                tone->in_repeat = 0;
            continue;
        case 0x0e: /* Dequeue into slot mode, then run 07. */
            if (!tone->fifo_count) continue;
            pop_mode(tone);
            event->value = tone->mode;
            if (tone->in_repeat) goto invalid;
            if (!tone->passes || --tone->passes)
                tone->cursor = 0;
            return 1;
        case 0x07: /* Finite passes; original zero means indefinite. */
            if (tone->in_repeat) goto invalid;
            if (!tone->passes || --tone->passes)
                tone->cursor = 0;
            continue;
        case 0x08: /* Countdown shared with opcode 09 at slot +24. */
            arg = tone_byte(tone);
            if (arg < 0) goto invalid;
            if (tone->step_count == 255U)
                tone->step_count = (unsigned char)arg;
            if (tone->step_count == 0) {
                if (tone->gain < 9U) ++tone->gain;
                tone->step_count = (unsigned char)arg;
            } else {
                --tone->step_count;
            }
            event->value = (unsigned char)arg;
            event->gain = tone->gain;
            return 1;
        case 0x09:
            /* F2 starts only at gain 9, beginning instead at 6. */
            if (tone->step_count == 255U &&
                (tone->mode != 0xf2 || tone->gain == 9U)) {
                tone->step_count = 0;
                tone->ramp_seen = tone->ramp_pending = 1;
                tone->gain = event->gain = tone->mode == 0xf2 ? 6 : 0;
                tone->gain_due = tone->timestamp + 800UL * NICKEL_TONE_UNIT;
            }
            return 1;
        case 0x0a:
            arg = tone_byte(tone);
            if (arg < 0) goto invalid;
            event->value = (unsigned char)arg;
            return 1;
        case 0x0b:
            /* Firmware can yield/rewind after a zero-duration command;
             * reject this service-specific sequence in offline use. */
            if (tone->zero_duration || tone->in_repeat ||
                tone->cursor != tone->source.size) goto invalid;
            tone->done = 1;
            return 0;
        case 0x0d: /* Wait without consuming the byte. */
            if (tone->fifo_count) continue;
            --tone->cursor;
            tone->zero_duration = 0; /* Next service dispatch has fresh local state. */
            event->kind = NICKEL_TONE_WAIT;
            return 1;
        case 0x0f:
        case 0x10:
            tone->global_flag = event->value = (unsigned char)(op == 0x0f);
            return 1;
        default:
            /* 03 aliases note path. 11..3F produce wrapped signed IDs
             * (usually DSP-only). A9/AB..FF stop firmware; reject them. */
            if (op == 0xa9 || op > 0xaa) goto invalid;
            arg = tone_byte(tone);
            if (arg < 0) goto invalid;
            if (op == 0xaa)
                mapped = tone->mode;
            else if (op < 64)
                mapped = -((64 - op) * tone->scale / 10);
            else
                mapped = (op - 64) * tone->scale / 10;
            event->value = (unsigned char)arg;
            event->tone_id = (unsigned char)mapped;
            event->kind = event->tone_id ? NICKEL_TONE_NOTE : NICKEL_TONE_REST;
            event->duration = (nickel_u32)arg * NICKEL_TONE_UNIT;
            tone->timestamp += event->duration;
            tone->zero_duration = (unsigned char)(arg == 0);
            return 1;
        }
    }
invalid:
    tone->failed = 1;
    return -1;
}
