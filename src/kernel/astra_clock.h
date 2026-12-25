#ifndef ASTRA_CLOCK_H
#define ASTRA_CLOCK_H
/* A monotonic millisecond clock for the single-CPU browser event loop.
 * Calibrate TSC against PIT channel 2 instead of counting polling iterations.
 * Kernel code uses x87/integer registers; SSE is not enabled at boot. */
static unsigned long long clock_tsc_base;
static unsigned int clock_tsc_per_ms;
static unsigned long long clock_tsc(void){unsigned int lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));return ((unsigned long long)hi<<32)|lo;}
static int clock_init(void){
    unsigned int a=1,b,c,d;__asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));if(!(d&(1u<<4)))return 0;
    unsigned char saved=inb(0x61);outb(0x61,saved&~3u);
    outb(0x43,0xb0);outb(0x42,0x38);outb(0x42,0x5d); /* 23864 PIT ticks, ~20 ms */
    unsigned long long start=clock_tsc();outb(0x61,(saved&~3u)|1u);
    unsigned int guard=0;while(!(inb(0x61)&0x20)&&guard++<10000000u){}
    unsigned long long end=clock_tsc();outb(0x61,saved);
    if(guard>=10000000u||end<=start)return 0;
    clock_tsc_per_ms=(unsigned int)((end-start)/20u);clock_tsc_base=end;return clock_tsc_per_ms!=0;
}
static unsigned int clock_milliseconds(void){if(!clock_tsc_per_ms)return 0;return(unsigned int)((clock_tsc()-clock_tsc_base)/clock_tsc_per_ms);}
#endif
