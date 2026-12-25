#ifndef AEVUM_IDT64_H
#define AEVUM_IDT64_H

#include "cpu_tables64.h"

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} aevum_idt_gate64;

void idt_prepare64(const uintptr_t handlers[256]);

const aevum_descriptor64 *idt_register64(void);

#endif
