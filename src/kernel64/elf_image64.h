#ifndef AEVUM_ELF64_H
#define AEVUM_ELF64_H

#include <stddef.h>
#include <stdint.h>

#define ELF64_MAX_SEGMENTS 32
#define ELF64_IMAGE_BASE UINT64_C(0x10000000000)
#define ELF64_IMAGE_LIMIT UINT64_C(0x10040000000)
#define ELF64_STACK_TOP UINT64_C(0x00007ffffff00000)
#define ELF64_STACK_SIZE (64u*1024u)

typedef struct {
    uint64_t va;
    uint64_t size;
    uint64_t memory_size;
    uint64_t file_size;
    uint64_t data_offset;
    unsigned flags;
    void *allocation;
    unsigned char *pages;
} elf64_segment;

typedef struct {
    uint64_t entry, phdr, rsp;
    unsigned phnum, count;
    elf64_segment segment[ELF64_MAX_SEGMENTS];
    void *stack_allocation;
    unsigned char *stack;
} elf64_image;

int elf64_load64(const void *, size_t, elf64_image *);
int elf64_load_file64(const char *, elf64_image *);
int elf64_stack64(elf64_image *, const char *const *,
                 const char *const *);
void elf64_release64(elf64_image *);

#endif
