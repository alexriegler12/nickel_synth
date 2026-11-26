/* Host tool: dump decoded events or render a provisional monophonic preview.
 * Timing and tone-ID translation are hypotheses, not a firmware parser port. */
#include "nktone.h"
#include <stdio.h>
#include <string.h>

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
    int rc, dump, current = 0;
    if (argc != 2 && argc != 3)
        return 1;
    dump = argc == 3 && !strcmp(argv[1], "--events");
    if (argc == 3 && !dump)
        return 1;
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
    if (!nickel_tone_open(&tone, &source) || !nickel_nrt_init(&synth, 1)) {
        fclose(file);
        return 1;
    }
    while ((rc = nickel_tone_next(&tone, &event)) > 0) {
        if (dump) {
            printf("%u,%u,%u\n", event.kind, event.opcode, event.value);
            continue;
        }
        if (event.kind == NICKEL_TONE_CONTROL)
            continue; /* Preserve these in --events; gain behavior unresolved. */
        if (event.kind == NICKEL_TONE_REST) {
            if (current && !nickel_nrt_off(&synth)) { rc = -1; break; }
            current = 0;
        } else if (current != event.opcode) {
            if (current && !nickel_nrt_off(&synth)) { rc = -1; break; }
            /* Candidate mapping: 0x40 is rest, 0x6e maps to ID 46 (440 Hz). */
            if (!nickel_nrt_on(&synth, (unsigned char)(event.opcode - 64))) {
                rc = -1; break;
            }
            current = event.opcode;
        }
        if (!ticks((unsigned long)event.value * 8UL)) { rc = -1; break; }
    }
    fclose(file);
    if (rc < 0)
        return 2;
    if (!dump && (!nickel_nrt_off(&synth) || !ticks(100)))
        return 3;
    return 0;
}
