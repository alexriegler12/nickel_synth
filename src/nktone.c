/* Portable reconstruction of the corpus-observed command interpreter at
 * RM-4 0x01081e70. Unlike the firmware, reject out-of-range reads and
 * unsupported opcodes instead of executing arbitrary memory contents. */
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
    if (tone_byte(tone) != 0 || tone_byte(tone) != 2 ||
        tone_byte(tone) != 252 || tone_byte(tone) != 9) {
        tone->failed = 1;
        return 0;
    }
    /* Keep the initial gain-ramp command visible, even at time zero. */
    tone->cursor = 3;
    return 1;
}

int nickel_tone_open(NickelTone *tone, const NickelSource *source)
{
    return nickel_tone_open_ex(tone, source, 1, 10);
}

int nickel_tone_set_gain(NickelTone *tone, unsigned int target)
{
    if (!tone || tone->cursor != 3 || tone->ramp_seen || target > 9U)
        return 0;
    tone->gain = tone->gain_target = (unsigned char)target;
    return 1;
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
    int op, arg;
    if (!tone || !event || tone->failed || !tone->source.read)
        return -1;
    if (tone->done)
        return 0;
    gain_advance(tone);
    while (tone->budget) {
        --tone->budget;
        op = tone_byte(tone);
        if (op == 7) {
            /* Original outer-pass count is decremented at 0x01081f10. */
            if (tone->in_repeat || tone_byte(tone) != 11 ||
                tone->cursor != tone->source.size)
                break;
            if (--tone->passes) {
                tone->cursor = 3;
                continue;
            }
            tone->done = 1;
            return 0;
        }
        if (op == 5) {
            arg = tone_byte(tone);
            if (arg <= 0 || arg == 255 || tone->in_repeat)
                break;
            tone->repeat_start = tone->cursor;
            tone->remaining = (unsigned char)arg;
            tone->in_repeat = 1;
            continue;
        }
        if (op == 6) {
            if (!tone->in_repeat)
                break;
            if (--tone->remaining)
                tone->cursor = tone->repeat_start;
            else
                tone->in_repeat = 0;
            continue;
        }
        event->opcode = (unsigned char)op;
        event->value = 0;
        event->tone_id = 0;
        event->gain = tone->gain;
        event->timestamp = tone->timestamp;
        event->duration = 0;
        event->kind = NICKEL_TONE_CONTROL;
        if (op == 9) {
            /* Normal f1 playback: ramp is armed only once per slot. */
            if (!tone->ramp_seen) {
                tone->ramp_seen = tone->ramp_pending = 1;
                tone->gain = event->gain = 0;
                tone->gain_due = tone->timestamp + 800UL * NICKEL_TONE_UNIT;
            }
            return 1;
        }
        if (op == 10 || (op >= 64 && op <= 168)) {
            arg = tone_byte(tone);
            if (arg < 0)
                break;
            event->value = (unsigned char)arg;
            if (op != 10) {
                /* Original integer multiply and divide by ten at 0x01082040.
                 * At 0x010820d6, duration is multiplied by five. */
                event->tone_id = (unsigned char)((op - 64) * tone->scale / 10);
                event->kind = event->tone_id ? NICKEL_TONE_NOTE : NICKEL_TONE_REST;
                event->duration = (nickel_u32)arg * NICKEL_TONE_UNIT;
                tone->timestamp += event->duration;
            }
            return 1;
        }
        break;
    }
    tone->failed = 1;
    return -1;
}
