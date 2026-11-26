#include "nickel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static Nickel a,b;
static nickel_i16 x[512],y[512];
static const unsigned char midi[] = {
    'M','T','h','d',0,0,0,6,0,0,0,1,0,96,
    'M','T','r','k',0,0,0,15,
    0,0xc0,0,0,0x90,60,100,96,0x80,60,0,0,0xff,0x2f,0
};
#if NICKEL_TRACKS > 0 && NICKEL_STD_TIMING
static const unsigned char tempo_midi[] = {
    'M','T','h','d',0,0,0,6,0,0,0,1,0,100,
    'M','T','r','k',0,0,0,19,
    10,0x90,60,100,10,0xff,0x51,3,3,0xd0,0x90,
    10,0x80,60,0,1,0xff,0x2f,0
};
#endif
int main(void)
{
    unsigned int i, j, n = (unsigned int)(NICKEL_RATE / 1000UL) * (1U + NICKEL_OUTPUT_2X);
    unsigned long nonzero=0;
    long r, s;
    assert(nickel_live_init(&a,NICKEL_VOICES,(unsigned int)(NICKEL_RATE/1000UL)));
    assert(nickel_live_init(&b,NICKEL_VOICES,(unsigned int)(NICKEL_RATE/1000UL)));
    assert(!nickel_event(&a,0x90,128,100));
    for (i=0;i<NICKEL_VOICES;++i) {
        assert(nickel_event(&a,0x90,(unsigned char)(48+i%40),100));
        assert(nickel_event(&b,0x90,(unsigned char)(48+i%40),100));
    }
    for (i=0;i<100;++i) {
        assert(nickel_render_tick(&a,x,512)==(long)n);
        for (j=0;j<n;j+=1U+NICKEL_OUTPUT_2X)
            assert(nickel_render(&b,y+j,1U+NICKEL_OUTPUT_2X)==(long)(1U+NICKEL_OUTPUT_2X));
        assert(memcmp(x,y,n*sizeof(x[0]))==0);
        for (j=0;j<n;++j) if (x[j]) ++nonzero;
    }
    assert(nonzero);
#if NICKEL_PCM8
    {
        unsigned char u8[16];
        assert(nickel_live_init(&a,1,(unsigned int)(NICKEL_RATE/1000UL)));
        assert(nickel_live_init(&b,1,(unsigned int)(NICKEL_RATE/1000UL)));
        assert(nickel_event(&a,0x90,60,100)); assert(nickel_event(&b,0x90,60,100));
        assert(nickel_render(&a,x,16)==16); assert(nickel_render_u8(&b,u8,16)==16);
        for (j=0;j<16;++j) assert(u8[j]==(unsigned char)(((nickel_u16)((long)x[j]+16384L))>>7));
        /* Restore sustained chord state for the remainder of this test. */
        assert(nickel_live_init(&a,NICKEL_VOICES,(unsigned int)(NICKEL_RATE/1000UL)));
        for (j=0;j<NICKEL_VOICES;++j) assert(nickel_event(&a,0x90,(unsigned char)(48+j%40),100));
        for (i=0;i<100;++i) assert(nickel_render_tick(&a,x,512)==(long)n);
    }
#endif
#if NICKEL_GM_BEND
    {
        nickel_u32 step = a.voice[0].layer[0].step;
        assert(nickel_event(&a,0xe0,127,127));
        assert(a.voice[0].layer[0].step > step);
        assert(nickel_event(&a,0xe0,0,64));
        assert(a.voice[0].layer[0].step == step);
    }
#endif
    for (i=0;i<NICKEL_VOICES;++i) assert(nickel_event(&a,0x80,(unsigned char)(48+i%40),0));
    for (i=0;i<1000 && !nickel_idle(&a);++i) assert(nickel_render_tick(&a,x,512)==(long)n);
#if NICKEL_VOICES <= 40
    assert(nickel_idle(&a));
#endif
    nickel_stop(&a); assert(nickel_render(&a,x,512)==-1);
#if NICKEL_NRT
    assert(nickel_nrt_init(&a,1)); assert(nickel_nrt_on(&a,46));
    assert(nickel_render_tick(&a,x,512)==(long)n);
    assert(nickel_nrt_off(&a)); assert(!nickel_nrt_on(&a,105));
    for (i=0;i<1000 && !nickel_idle(&a);++i) assert(nickel_render_tick(&a,x,512)==(long)n);
    assert(nickel_idle(&a));
#endif
#if NICKEL_TRACKS > 0
    assert(!nickel_midi_open_memory(&a,midi,sizeof(midi)-1,1));
    assert(nickel_midi_open_memory(&a,midi,sizeof(midi),1));
    assert(nickel_midi_open_memory(&b,midi,sizeof(midi),1));
    for (i=0;i<10000;++i) {
        r=nickel_render(&a,x,256); s=nickel_render(&b,y,256);
        assert(r==s && r>=0); if (!r) break;
        assert(memcmp(x,y,(size_t)r*sizeof(x[0]))==0);
    }
    assert(i<10000 && nickel_idle(&a)); assert(nickel_rewind(&a));
#if NICKEL_STD_TIMING
    {
        unsigned long remain, count;
        assert(nickel_midi_open_memory(&a,tempo_midi,sizeof(tempo_midi),1));
        remain=NICKEL_OUTPUT_RATE/20UL;
        while(remain) {
            count=remain>512UL ? 512UL : remain;
            assert(nickel_render(&a,x,(unsigned int)count)==(long)count);
            for(j=0;j<count;++j) assert(!x[j]);
            remain-=count;
        }
        assert(a.clock==10U);
        remain=NICKEL_OUTPUT_RATE/20UL;
        while(remain) {
            count=remain>512UL ? 512UL : remain;
            assert(nickel_render(&a,x,(unsigned int)count)==(long)count);
            remain-=count;
        }
        assert(a.clock==20U && a.tempo==500000UL);
        assert(nickel_render(&a,x,1U+NICKEL_OUTPUT_2X)==(long)(1U+NICKEL_OUTPUT_2X));
        assert(a.clock==21U && a.tempo==250000UL);
        assert(a.time_base==NICKEL_RATE/400UL);
    }
#endif
#else
    (void)midi; (void)r; (void)s;
    assert(!nickel_midi_open_memory(&a,midi,sizeof(midi),1));
#endif
    printf("PASS rate=%lu voices=%d layers=%d tracks=%d state=%lu mix=%d\n",NICKEL_OUTPUT_RATE,NICKEL_VOICES,NICKEL_LAYERS,NICKEL_TRACKS,(unsigned long)sizeof(Nickel),NICKEL_MIX_FRAMES);
    return 0;
}
