#include <stddef.h>
#define alloca(n) __builtin_alloca(n)
size_t malloc_usable_size(void *);
void *malloc(size_t);
void *calloc(size_t,size_t);
void *realloc(void *,size_t);
void free(void *);
void abort(void) __attribute__((noreturn));
int abs(int);
void qsort(void *,size_t,size_t,int (*)(const void *,const void *));
long strtol(const char *,char **,int);
