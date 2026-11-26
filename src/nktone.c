/* Legacy PPM command stream reader. The observed grammar is independent of
 * the NRT synthesis implementation. Unknown commands fail closed. */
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

int nickel_tone_open(NickelTone *tone, const NickelSource *source)
{
    if (!tone || !source || !source->read)
        return 0;
    memset(tone, 0, sizeof(*tone));
    tone->source = *source;
    tone->budget = NICKEL_TONE_LIMIT;
    if (tone_byte(tone) != 0 || tone_byte(tone) != 2 ||
        tone_byte(tone) != 252 || tone_byte(tone) != 9) {
        tone->failed = 1;
        return 0;
    }
    return 1;
}

int nickel_tone_next(NickelTone *tone, NickelToneEvent *event)
{
    int op, arg;
    NickelToneLoop *loop;
    if (!tone || !event || tone->failed || !tone->source.read)
        return -1;
    if (tone->done)
        return 0;
    while (tone->budget) {
        --tone->budget;
        op = tone_byte(tone);
        if (op == 7) {
            /* The outer ringtone repetition policy is owned by the caller.
             * A finite decode ends here; it does not loop indefinitely. */
            if (tone->depth || tone_byte(tone) != 11 ||
                tone->cursor != tone->source.size)
                break;
            tone->done = 1;
            return 0;
        }
        if (op == 5) {
            arg = tone_byte(tone);
            if (arg <= 0 || tone->depth == NICKEL_TONE_DEPTH)
                break;
            loop = &tone->loop[tone->depth++];
            loop->start = tone->cursor;
            loop->remaining = (unsigned char)arg;
            continue;
        }
        if (op == 6) {
            if (!tone->depth)
                break;
            loop = &tone->loop[tone->depth - 1U];
            if (--loop->remaining)
                tone->cursor = loop->start;
            else
                --tone->depth;
            continue;
        }
        event->opcode = (unsigned char)op;
        event->value = 0;
        event->kind = NICKEL_TONE_CONTROL;
        if (op == 9)
            return 1;
        if (op == 10 || op == 64 || (op >= 110 && op <= 168)) {
            arg = tone_byte(tone);
            if (arg < 0)
                break;
            event->value = (unsigned char)arg;
            if (op == 64)
                event->kind = NICKEL_TONE_REST;
            else if (op >= 110)
                event->kind = NICKEL_TONE_NOTE;
            return 1;
        }
        break;
    }
    tone->failed = 1;
    return -1;
}
