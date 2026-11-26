/* Host tool: dump decoded events, render a preview or use the verified MCU path.
 * Timing and note IDs are firmware-traced; analog output is a preview. */
#include "nktone.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static Nickel synth;
static NickelTone tone;
static nickel_i16 pcm[80];

static int file_read(void *user, nickel_u32 offset)
{
    FILE *file = (FILE *)user;
    if (offset > (nickel_u32)LONG_MAX || fseek(file, (long)offset, SEEK_SET))
        return -1;
    return fgetc(file);
}

static int ticks(unsigned long count)
{
    unsigned int i;
    long n;
    nickel_u16 sample;
    while (count--) {
        n = nickel_render_tick(&synth, pcm, sizeof(pcm)/sizeof(pcm[0]));
        if (n <= 0)
            return 0;
        for (i = 0; i < (unsigned int)n; ++i) {
            sample = (nickel_u16)pcm[i];
            if (putchar(sample & 255U) == EOF || putchar(sample >> 8) == EOF)
                return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    FILE *file;
    long size;
    NickelSource source;
    NickelToneEvent event;
    int rc, dump, current = 0, mcu;
    unsigned int passes = 1, scale = 10;
    if (argc != 2 && argc != 3 && argc != 5)
        return 1;
    mcu = argc == 3 && !strcmp(argv[1], "--mcu");
    dump = argc >= 3 && !strcmp(argv[1], "--events") ? 1 :
           argc >= 3 && !strcmp(argv[1], "--schedule") ? 2 :
           argc >= 3 && !strcmp(argv[1], "--notes") ? 3 : 0;
    if (argc == 5 && (dump == 2 || dump == 3)) {
        passes = (unsigned int)atoi(argv[2]);
        scale = (unsigned int)atoi(argv[3]);
    }
    if (argc >= 3 && !dump && !mcu)
        return 1;
    if (mcu && (NICKEL_RATE != 20000UL || !NICKEL_OUTPUT_2X || NICKEL_NRT_QUEUE < 8)) {
        fputs("MCU mode requires the original 20 kHz/2x configuration and NRT queue.\n", stderr);
        return 1;
    }
    file = fopen(argv[argc - 1], "rb");
    if (!file)
        return 1;
    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < 0 ||
        (unsigned long)size > 4294967295UL) {
        fclose(file);
        return 1;
    }
    source.read = file_read;
    source.user = file;
    source.size = (nickel_u32)size;
    if (!nickel_tone_open_ex(&tone, &source, passes, scale) || !nickel_nrt_init(&synth, 1)) {
        fclose(file);
        return 1;
    }
    while ((rc = nickel_tone_next(&tone, &event)) > 0) {
        if (event.kind == NICKEL_TONE_WAIT) {
            fputs("Tone awaits an external mode byte.\n", stderr);
            rc = -1; break;
        }
        if (dump == 3) {
            if (event.kind == NICKEL_TONE_NOTE || event.kind == NICKEL_TONE_REST)
                printf("%lu,%u,%u,%u,%u\n", (unsigned long)event.timestamp,
                       event.opcode, event.tone_id, event.value, event.gain);
            continue;
        }
        if (dump == 2) {
            printf("%lu,%u,%u,%u\n", (unsigned long)event.timestamp,
                   event.opcode, (event.kind == NICKEL_TONE_CONTROL || event.kind == NICKEL_TONE_DSP) ? event.value : event.tone_id,
                   event.kind == NICKEL_TONE_CONTROL ? 0U :
                   event.kind == NICKEL_TONE_DSP ? (unsigned int)(event.duration / NICKEL_TONE_UNIT) : event.value);
            continue;
        }
        if (dump) {
            printf("%u,%u,%u\n", event.kind, event.opcode, event.value);
            continue;
        }
        if (event.kind == NICKEL_TONE_DSP || event.tone_id >= 105U || tone.mode == 0xf0) {
            fputs("Tone requires an external audio route.\n", stderr);
            rc = -1; break;
        }
        if (event.kind == NICKEL_TONE_CONTROL)
            continue; /* Preserve these in --events; physical control output is not simulated. */
#if NICKEL_NRT_QUEUE > 0
        if (mcu) {
            /* Original audio task schedules each note or rest 75 ticks in
             * the future (0x01076c4e). The queue inserts transition releases. */
            if (event.tone_id) {
                if (!nickel_nrt_queue_on(&synth, event.tone_id, event.timestamp + 75UL)) {
                    fputs("NRT queue rejected note; use the reference 64-entry profile.\n", stderr);
                    rc = -1; break;
                }
            } else {
                /* Repeated rests legitimately find no outstanding note. */
                (void)nickel_nrt_queue_off(&synth, event.timestamp + 75UL);
            }
            if (!ticks((unsigned long)event.duration)) { rc = -1; break; }
            continue;
        }
#endif
        if (event.kind == NICKEL_TONE_REST) {
            if (current && !nickel_nrt_off(&synth)) { rc = -1; break; }
            current = 0;
        } else if (current != event.tone_id) {
            if (current && !nickel_nrt_off(&synth)) { rc = -1; break; }
            /* Use the firmware-confirmed tone ID. */
            if (!nickel_nrt_on(&synth, event.tone_id)) {
                rc = -1; break;
            }
            current = event.tone_id;
        }
        if (!ticks((unsigned long)event.duration)) { rc = -1; break; }
    }
    fclose(file);
    if (rc < 0)
        return 2;
#if NICKEL_NRT_QUEUE > 0
    if (mcu) {
        (void)nickel_nrt_queue_off(&synth, tone.timestamp + 75UL);
        return ticks(175) ? 0 : 3;
    }
#endif
    if (!dump && (!nickel_nrt_off(&synth) || !ticks(100)))
        return 3;
    return 0;
}
