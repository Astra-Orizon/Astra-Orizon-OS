#ifndef ASTRA_STDIO_H
#define ASTRA_STDIO_H

#include <stdarg.h>
#include <stddef.h>

typedef struct AstraFile FILE;

int snprintf(char *buffer, size_t size, const char *format, ...);
int sprintf(char *buffer, const char *format, ...);

#endif
