#ifndef AEVUM_CPU_TABLES64_H
#define AEVUM_CPU_TABLES64_H

#include <stdint.h>

#define AEVUM_KERNEL_CODE 0x08
#define AEVUM_KERNEL_DATA 0x10
#define AEVUM_USER_DATA   0x1B
#define AEVUM_USER_CODE   0x23
#define AEVUM_TSS        0x28

typedef struct __attribute__((packed)) {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap;
} aevum_tss64;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} aevum_descriptor64;

void cpu_tables_prepare64(void);

const aevum_descriptor64 *cpu_gdtr64(void);
const aevum_tss64 *cpu_tss64(void);

#endif
