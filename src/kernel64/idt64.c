#include "idt64.h"
#include <string.h>

static aevum_idt_gate64 idt[256]
    __attribute__((aligned(16)));

static aevum_descriptor64 idtr;

_Static_assert(sizeof(aevum_idt_gate64)==16,
               "Invalid IDT gate size");

void idt_prepare64(const uintptr_t handlers[256])
{
    memset(idt,0,sizeof(idt));

    for(unsigned i=0;i<256;i++){
        uintptr_t address=handlers[i];

        if(!address)continue;

        idt[i].offset_low=address&0xffff;
        idt[i].selector=AEVUM_KERNEL_CODE;

        /* Dedicated emergency stack for double faults. */
        idt[i].ist=(i==8)?1:0;

        /* Present, Ring 0, interrupt gate. */
        idt[i].attributes=(i==0xa0)?0xee:0x8e;

        idt[i].offset_middle=(address>>16)&0xffff;
        idt[i].offset_high=address>>32;
        idt[i].reserved=0;
    }

    idtr.limit=sizeof(idt)-1;
    idtr.base=(uintptr_t)idt;
}

const aevum_descriptor64 *idt_register64(void)
{
    return &idtr;
}
