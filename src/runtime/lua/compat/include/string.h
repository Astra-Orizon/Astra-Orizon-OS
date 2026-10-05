#ifndef ASTRA_STRING_H
#define ASTRA_STRING_H

#include <stddef.h>

void *memcpy(void *destination, const void *source, size_t size);
void *memmove(void *destination, const void *source, size_t size);
void *memset(void *destination, int value, size_t size);
int memcmp(const void *left, const void *right, size_t size);
size_t strlen(const char *text);
char *strcpy(char *destination, const char *source);
int strcmp(const char *left, const char *right);
int strcoll(const char *left, const char *right);
char *strchr(const char *text, int character);
char *strpbrk(const char *text, const char *accept);
size_t strspn(const char *text, const char *accept);

#endif
