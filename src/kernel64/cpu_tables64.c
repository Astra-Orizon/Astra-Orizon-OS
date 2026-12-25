#include "cpu_tables64.h"
#include <string.h>

static uint64_t gdt[7]
    __attribute__((aligned(16)));

static aevum_tss64 tss
    __attribute__((aligned(16)));

static aevum_descriptor64 gdtr;

static unsigned char kernel_stack[65536]
    __attribute__((aligned(16)));

static unsigned char fault_stack[32768]
    __attribute__((aligned(16)));

_Static_assert(sizeof(aevum_tss64)==104,
               "Invalid TSS size");

_Static_assert(sizeof(aevum_descriptor64)==10,
               "Invalid GDTR size");

void cpu_tables_prepare64(void)
{
    memset(gdt,0,sizeof(gdt));
    memset(&tss,0,sizeof(tss));

    gdt[0]=0;

    /* Ring 0 code and data. */
    gdt[1]=UINT64_C(0x00AF9A000000FFFF);
    gdt[2]=UINT64_C(0x00CF92000000FFFF);

    /* Ring 3 data and code. */
    gdt[3]=UINT64_C(0x00CFF2000000FFFF);
    gdt[4]=UINT64_C(0x00AFFA000000FFFF);

    tss.rsp[0]=(uintptr_t)
        (kernel_stack+sizeof(kernel_stack));

    tss.ist[0]=(uintptr_t)
        (fault_stack+sizeof(fault_stack));

    /* Disable application access to I/O ports. */
    tss.iomap=sizeof(tss);

    uint64_t base=(uintptr_t)&tss;
    uint64_t limit=sizeof(tss)-1;

    gdt[5]=(limit&0xffff)
        | ((base&0xffffff)<<16)
        | (UINT64_C(0x89)<<40)
        | (((limit>>16)&15)<<48)
        | (((base>>24)&255)<<56);

    gdt[6]=base>>32;

    gdtr.limit=sizeof(gdt)-1;
    gdtr.base=(uintptr_t)gdt;
}

const aevum_descriptor64 *cpu_gdtr64(void)
{
    return &gdtr;
}

const aevum_tss64 *cpu_tss64(void)
{
    return &tss;
}
