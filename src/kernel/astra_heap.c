#include "astra_heap.h"

/* General-purpose kernel heap, independent of Lua's private arena. */

#define ASTRA_HEAP_SIZE (8u * 1024u * 1024u)
#define ASTRA_ALIGN     8u
#define BLOCK_MAGIC     0x41535452u

typedef struct astra_heap_block {
    unsigned int magic;
    unsigned int size;
    unsigned int free;
    struct astra_heap_block *next;
} astra_heap_block_t;

static unsigned char astra_heap_area[ASTRA_HEAP_SIZE];
static astra_heap_block_t *heap_first;
static unsigned int heap_ready;

static unsigned int align_up(unsigned int value)
{
    return (value + (ASTRA_ALIGN - 1u)) & ~(ASTRA_ALIGN - 1u);
}

static void byte_copy(unsigned char *dst, const unsigned char *src,
                      unsigned int length)
{
    for (unsigned int i = 0; i < length; i++)
        dst[i] = src[i];
}

static void byte_zero(unsigned char *dst, unsigned int length)
{
    for (unsigned int i = 0; i < length; i++)
        dst[i] = 0;
}

void astra_heap_init(void)
{
    heap_first = (astra_heap_block_t *)astra_heap_area;
    heap_first->magic = BLOCK_MAGIC;
    heap_first->size = ASTRA_HEAP_SIZE - (unsigned int)sizeof(*heap_first);
    heap_first->free = 1;
    heap_first->next = 0;
    heap_ready = 1;
}

static void split_block(astra_heap_block_t *block, unsigned int size)
{
    unsigned int header = (unsigned int)sizeof(*block);
    if (block->size <= size + header + ASTRA_ALIGN)
        return;

    astra_heap_block_t *next =
        (astra_heap_block_t *)((unsigned char *)(block + 1) + size);
    next->magic = BLOCK_MAGIC;
    next->size = block->size - size - header;
    next->free = 1;
    next->next = block->next;
    block->size = size;
    block->next = next;
}

void *astra_malloc(astra_size_t requested)
{
    if (!heap_ready)
        astra_heap_init();
    if (!requested || requested > ASTRA_HEAP_SIZE - ASTRA_ALIGN)
        return 0;

    unsigned int size = align_up(requested);
    for (astra_heap_block_t *block = heap_first; block; block = block->next) {
        if (block->magic != BLOCK_MAGIC)
            return 0;
        if (block->free && block->size >= size) {
            split_block(block, size);
            block->free = 0;
            return (void *)(block + 1);
        }
    }
    return 0;
}

static void merge_free_blocks(void)
{
    astra_heap_block_t *block = heap_first;
    while (block && block->next) {
        if (block->free && block->next->free) {
            astra_heap_block_t *next = block->next;
            block->size += (unsigned int)sizeof(*block) + next->size;
            block->next = next->next;
            continue;
        }
        block = block->next;
    }
}

void astra_free(void *pointer)
{
    if (!pointer)
        return;
    astra_heap_block_t *block = ((astra_heap_block_t *)pointer) - 1;
    if (block->magic != BLOCK_MAGIC)
        return;
    block->free = 1;
    merge_free_blocks();
}

void *astra_calloc(astra_size_t count, astra_size_t size)
{
    if (!count || !size || count > 0xffffffffu / size)
        return 0;
    unsigned int total = count * size;
    void *pointer = astra_malloc(total);
    if (pointer)
        byte_zero((unsigned char *)pointer, total);
    return pointer;
}

void *astra_realloc(void *pointer, astra_size_t requested)
{
    if (requested > ASTRA_HEAP_SIZE - ASTRA_ALIGN) return 0;
    if (!pointer)
        return astra_malloc(requested);
    if (!requested) {
        astra_free(pointer);
        return 0;
    }

    astra_heap_block_t *old = ((astra_heap_block_t *)pointer) - 1;
    if (old->magic != BLOCK_MAGIC)
        return 0;
    unsigned int wanted = align_up(requested);
    if (old->size >= wanted) {
        split_block(old, wanted);
        return pointer;
    }

    void *replacement = astra_malloc(wanted);
    if (!replacement)
        return 0;
    byte_copy((unsigned char *)replacement, (const unsigned char *)pointer,
              old->size);
    astra_free(pointer);
    return replacement;
}

astra_size_t astra_heap_capacity(void)
{
    return ASTRA_HEAP_SIZE;
}

astra_size_t astra_heap_used(void)
{
    if (!heap_ready)
        return 0;
    unsigned int used = 0;
    for (astra_heap_block_t *block = heap_first; block; block = block->next)
        if (!block->free)
            used += block->size;
    return used;
}

astra_size_t astra_heap_free(void)
{
    if (!heap_ready)
        return ASTRA_HEAP_SIZE;
    unsigned int available = 0;
    for (astra_heap_block_t *block = heap_first; block; block = block->next)
        if (block->free)
            available += block->size;
    return available;
}

void *malloc(unsigned int size) { return astra_malloc(size); }
void *calloc(unsigned int count, unsigned int size)
{
    return astra_calloc(count, size);
}
void *realloc(void *pointer, unsigned int size)
{
    return astra_realloc(pointer, size);
}
void free(void *pointer) { astra_free(pointer); }

unsigned int malloc_usable_size(void *pointer)
{
    if (!pointer) return 0;
    astra_heap_block_t *block = ((astra_heap_block_t *)pointer) - 1;
    return block->magic == BLOCK_MAGIC && !block->free ? block->size : 0;
}
