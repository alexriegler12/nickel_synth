/* AVR128DB28, 24 MHz, DAC on PD6. Requires a recent AVR-GCC device pack.
 * This is a hardware benchmark/demo, not a simulator or cycle estimate.
 * Probe PA2 for render timing, or inspect the volatile counters in a debugger.
 * Do not connect a low-impedance speaker directly to the DAC output. */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/cpufunc.h>
#include "nickel.h"
#define CPU_HZ 24000000UL
#define TICK_FRAMES (NICKEL_RATE / 1000UL)
#define TICK_WORDS (TICK_FRAMES * (1UL + NICKEL_OUTPUT_2X))
#define RING_MASK 127U
#if TICK_WORDS >= 128 || (NICKEL_RATE % 1000UL) != 0
#error Benchmark needs an integral millisecond tick and fewer than 128 output words
#endif
#if CPU_HZ % NICKEL_OUTPUT_RATE != 0
#error Benchmark requires an exact integer sample timer divisor
#endif
static Nickel synth;
static nickel_i16 pcm[TICK_WORDS];
static volatile unsigned char read_pos, write_pos;
static volatile nickel_u16 ring[128];
volatile nickel_u32 nickel_underruns, nickel_late_ticks, nickel_timer_overflows, nickel_ticks;
volatile nickel_u16 nickel_peak_cycles;
static unsigned char note_base = 48U;
ISR(TCB0_INT_vect)
{
    unsigned char r = read_pos;
    if (r != write_pos) {
        DAC0.DATA = ring[r];
        read_pos = (unsigned char)((r + 1U) & RING_MASK);
    } else {
        DAC0.DATA = 0x8000U;
        ++nickel_underruns;
    }
    TCB0.INTFLAGS = TCB_CAPT_bm;
}
static void chord(unsigned char base, unsigned char status)
{
    unsigned int i;
    for (i=0;i<NICKEL_VOICES;++i)
        nickel_event(&synth,status,(unsigned char)(base + i%24U),status == 0x90U ? 110U : 0U);
}
static unsigned int free_words(void)
{
    return (unsigned int)((read_pos - write_pos - 1U) & RING_MASK);
}
static int produce(void)
{
    unsigned int i;
    unsigned char w;
    nickel_u16 elapsed;
    long n;
    /* TCB1 counts CPU clocks. Reset before measuring a complete control tick,
     * including the DAC interrupt overhead and ring conversion. */
    TCB1.CNT = 0;
    TCB1.INTFLAGS = TCB_CAPT_bm;
    PORTA.OUTSET = PIN2_bm;
    if (nickel_ticks && (nickel_ticks % 1000UL) == 0U) {
        chord(note_base,0x80U);
        note_base = note_base == 48U ? 55U : 48U;
        chord(note_base,0x90U);
    }
    n = nickel_render_tick(&synth,pcm,(unsigned int)TICK_WORDS);
    if (n != (long)TICK_WORDS) return 0;
    w = write_pos;
    for (i=0;i<(unsigned int)n;++i) {
        /* Native signed PCM is -16384..16383; 10-bit DAC is left aligned. */
        ring[w] = (nickel_u16)(((nickel_u16)((long)pcm[i] + 16384L) >> 5) << 6);
        w = (unsigned char)((w + 1U) & RING_MASK);
    }
    write_pos = w;
    PORTA.OUTCLR = PIN2_bm;
    elapsed = TCB1.CNT;
    if (TCB1.INTFLAGS & TCB_CAPT_bm) {
        ++nickel_timer_overflows;
        ++nickel_late_ticks;
    } else {
        if (elapsed > nickel_peak_cycles) nickel_peak_cycles = elapsed;
        if (elapsed > CPU_HZ/1000UL) ++nickel_late_ticks;
    }
    ++nickel_ticks;
    return 1;
}
int main(void)
{
    /* Reset clock source is OSCHF; change it to 24 MHz, no prescale. */
    _PROTECTED_WRITE(CLKCTRL.OSCHFCTRLA,CLKCTRL_FRQSEL_24M_gc);
    _PROTECTED_WRITE(CLKCTRL.MCLKCTRLB,0);
    PORTA.DIRSET = PIN2_bm;
    PORTD.PIN6CTRL = PORT_ISC_INPUT_DISABLE_gc;
    PORTD.DIRCLR = PIN6_bm;
    VREF.DAC0REF = VREF_REFSEL_2V048_gc;
    DAC0.DATA = 0x8000U;
    DAC0.CTRLA = DAC_ENABLE_bm | DAC_OUTEN_bm;
    TCB1.CTRLB = TCB_CNTMODE_INT_gc;
    TCB1.CCMP = 0xffffU;
    TCB1.CTRLA = TCB_CLKSEL_CLKDIV1_gc | TCB_ENABLE_bm;
    if (!nickel_live_init(&synth,NICKEL_VOICES,(unsigned int)TICK_FRAMES)) for (;;) {}
    chord(note_base,0x90U);
    while (free_words() >= TICK_WORDS) if (!produce()) for (;;) {}
    /* Exclude priming from statistics. */
    nickel_peak_cycles = 0; nickel_late_ticks = 0; nickel_timer_overflows = 0;
    TCB0.CTRLB = TCB_CNTMODE_INT_gc;
    TCB0.CCMP = (nickel_u16)(CPU_HZ/NICKEL_OUTPUT_RATE - 1UL);
    TCB0.INTFLAGS = TCB_CAPT_bm;
    TCB0.INTCTRL = TCB_CAPT_bm;
    TCB0.CTRLA = TCB_CLKSEL_CLKDIV1_gc | TCB_ENABLE_bm;
    sei();
    for (;;) {
        if (free_words() >= TICK_WORDS && !produce()) for (;;) {}
    }
}
