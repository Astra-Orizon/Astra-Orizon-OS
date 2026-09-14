#ifndef ASTRA_STDLIB_H
#define ASTRA_STDLIB_H

void abort(void) __attribute__((noreturn));
int abs(int value);
float strtof(const char *text, char **end_pointer);

#endif
