#ifndef ASTRA_HEAP_H
#define ASTRA_HEAP_H

typedef unsigned int astra_size_t;

void astra_heap_init(void);
void *astra_malloc(astra_size_t size);
void *astra_calloc(astra_size_t count, astra_size_t size);
void *astra_realloc(void *ptr, astra_size_t size);
void astra_free(void *ptr);

astra_size_t astra_heap_capacity(void);
astra_size_t astra_heap_used(void);
astra_size_t astra_heap_free(void);

void *malloc(unsigned int size);
void *calloc(unsigned int count, unsigned int size);
void *realloc(void *ptr, unsigned int size);
void free(void *ptr);

#endif
