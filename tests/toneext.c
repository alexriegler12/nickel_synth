/* Host-only synthetic command test driver. All scheduling is in nktone.c. */
#include "nktone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char data[4096];
static int read_byte(void *user, nickel_u32 offset)
{
    return ((const unsigned char *)user)[offset];
}

static unsigned int number(const char *text)
{
    return (unsigned int)strtoul(text, NULL, 0);
}

int main(int argc, char **argv)
{
    NickelTone tone;
    NickelToneEvent event;
    NickelSource source;
    FILE *file;
    int rc, i;
    unsigned int resume;
    if (argc < 7) return 1;
    file = fopen(argv[1], "rb");
    if (!file) return 1;
    source.size = (nickel_u32)fread(data, 1, sizeof(data), file);
    if (ferror(file) || !feof(file)) { fclose(file); return 1; }
    fclose(file);
    source.read = read_byte;
    source.user = data;
    if (!nickel_tone_open_ex(&tone, &source, number(argv[2]), number(argv[3])) ||
        !nickel_tone_set_mode(&tone, number(argv[4])) ||
        !nickel_tone_set_gain(&tone, number(argv[5]))) return 1;
    resume = number(argv[6]); /* 256 means do not resume a wait. */
    for (i = 7; i < argc; ++i)
        if (!nickel_tone_push_mode(&tone, number(argv[i]))) return 1;
    while ((rc = nickel_tone_next(&tone, &event)) > 0) {
        printf("%u,%u,%u,%u,%u,%lu,%lu,%u,%u\n",
               event.kind, event.opcode, event.value, event.gain, event.tone_id,
               (unsigned long)event.timestamp, (unsigned long)event.duration,
               tone.mode, tone.slot_config);
        if (event.kind == NICKEL_TONE_WAIT) {
            if (resume > 255U) return 0;
            if (!nickel_tone_push_mode(&tone, resume)) return 1;
            resume = 256U;
        }
    }
    return rc < 0 ? 2 : 0;
}
