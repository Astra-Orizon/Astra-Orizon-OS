#ifndef ASTRA_SYSCALL_H
#define ASTRA_SYSCALL_H
#include "astra_process.h"
#define ASTRA_SYSCALL_ABI 1u
#define ASTRA_SYS_WRITE 1u
#define ASTRA_SYS_ALLOC 2u
#define ASTRA_SYS_TIME 3u
typedef struct { unsigned int abi,number,arg0,arg1,arg2,arg3; } astra_syscall_frame_t;
unsigned int astra_syscall_dispatch(astra_process_t *process,astra_syscall_frame_t *frame);
#endif
