#include <stddef.h>

extern void *malloc(size_t size);
extern void free(void *ptr);

void *helix_malloc(size_t size)
{
    return malloc(size);
}

void helix_free(void *ptr)
{
    free(ptr);
}

int printf(const char *format, ...)
{
    (void)format;
    return 0;
}
