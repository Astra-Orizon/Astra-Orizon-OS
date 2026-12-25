#ifndef AEV_SETJMP_H
#define AEV_SETJMP_H
typedef unsigned long jmp_buf[9];
int setjmp(jmp_buf) __attribute__((returns_twice));
void longjmp(jmp_buf,int) __attribute__((noreturn));
#include <sys/types.h>
typedef struct {jmp_buf regs;sigset_t mask;int save;} sigjmp_buf[1];
int sigsetjmp(sigjmp_buf,int) __attribute__((returns_twice));
void siglongjmp(sigjmp_buf,int) __attribute__((noreturn));
#endif
