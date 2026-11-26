#include "nickel.h"
#include <stdio.h>
static Nickel synth;
static nickel_i16 out[128];
int main(void)
{
    unsigned long total=0;
    unsigned int i;
    long n;
    nickel_u16 x;
    if (!nickel_nrt_init(&synth,1) || !nickel_nrt_queue_on(&synth,46,0) ||
        !nickel_nrt_queue_on(&synth,49,200) || !nickel_nrt_queue_off(&synth,400)) return 1;
    while (total < NICKEL_OUTPUT_RATE) {
        n=nickel_render_tick(&synth,out,128);
        if (n <= 0) return 2;
        for (i=0;i<(unsigned int)n && total<NICKEL_OUTPUT_RATE;++i,++total) {
            x=(nickel_u16)out[i];
            if (putchar(x&255U)==EOF || putchar(x>>8)==EOF) return 3;
        }
    }
    return 0;
}
