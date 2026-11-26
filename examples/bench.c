/* Portable host bench: worst-ish dual-layer sustained chord, no I/O.
 * This measures the host CPU, not the AVR. See avr128db28 for target timing. */
#include "nickel.h"
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
static Nickel synth;
static nickel_i16 pcm[128];
int main(int argc, char **argv)
{
    unsigned long count = 100000UL, i;
    unsigned int j, n;
    nickel_u32 checksum = 0;
    clock_t start, elapsed;
    if (argc > 1) count = strtoul(argv[1],0,10);
    if (!count || !nickel_live_init(&synth,NICKEL_VOICES,(unsigned int)(NICKEL_RATE/1000UL))) return 1;
    n=(unsigned int)(NICKEL_RATE/1000UL)*(1U+NICKEL_OUTPUT_2X);
    for (j=0;j<NICKEL_VOICES;++j) nickel_event(&synth,0x90U,(unsigned char)(48U+j%24U),110U);
    start=clock();
    for (i=0;i<count;++i) {
        if (nickel_render_tick(&synth,pcm,128)!=(long)n) return 2;
        checksum += (nickel_u16)pcm[i%n];
    }
    elapsed=clock()-start;
    printf("%lu ticks, %lu internal frames, %lu clock ticks, CLOCKS_PER_SEC=%lu, checksum=%lu\n", count,count*(NICKEL_RATE/1000UL),(unsigned long)elapsed,(unsigned long)CLOCKS_PER_SEC,(unsigned long)checksum);
    return 0;
}
