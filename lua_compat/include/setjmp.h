#ifndef ASTRA_SETJMP_H
#define ASTRA_SETJMP_H

typedef unsigned long jmp_buf[6];

int astra_setjmp(jmp_buf environment) __attribute__((returns_twice));
void astra_longjmp(jmp_buf environment, int value) __attribute__((noreturn));

#define setjmp(environment) astra_setjmp(environment)
#define longjmp(environment, value) astra_longjmp(environment, value)

#endif
