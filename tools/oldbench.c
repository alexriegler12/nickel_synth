#include "nokia_s30_rm4_midi.h"
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
void s30_2300_event(Nokia2300Midi *, unsigned char, unsigned char, unsigned char, s30_u16);
void s30_2300_render_tick(Nokia2300Midi *, s30_i16 *);
static Nokia2300Midi s;
static s30_u32 mix[32];
static s30_i16 pcm[40];
int main(int argc,char **argv) {
 unsigned long i,count=100000UL; unsigned int j; s30_u32 sum=0; clock_t start,elapsed;
 if(argc>1)count=strtoul(argv[1],0,10);
 memset(&s,0,sizeof(s)); s.voices=6; s.samples_per_unit=20; s.mix=mix; s.mix_capacity=32; s.tempo=500000UL;
 if(!nokia2300_midi_rewind(&s))return 1;
 for(j=0;j<6;++j)s30_2300_event(&s,0x90,(unsigned char)(48+j),110,0);
 start=clock(); for(i=0;i<count;++i){s30_2300_render_tick(&s,pcm);sum+=(s30_u16)pcm[i%40];} elapsed=clock()-start;
 printf("%lu ticks, %lu internal frames, %lu clock ticks, CLOCKS_PER_SEC=%lu, checksum=%lu\n",count,count*20,(unsigned long)elapsed,(unsigned long)CLOCKS_PER_SEC,(unsigned long)sum); return 0;
}
