#include "astra_syscall.h"
 #include "astra_vm.h"
static unsigned int syscall_alloc(unsigned int size){if(!size)return 0;unsigned int pages=(size+ASTRA_VM_PAGE-1)/ASTRA_VM_PAGE;return astra_vm_alloc(pages,ASTRA_VM_READ|ASTRA_VM_WRITE);}
unsigned int astra_syscall_dispatch(astra_process_t *process,astra_syscall_frame_t *frame){
    if(!process||process->state!=1||!frame||frame->abi!=ASTRA_SYSCALL_ABI)return 0;
    if(frame->number==ASTRA_SYS_ALLOC)return syscall_alloc(frame->arg0);
    if(frame->number==ASTRA_SYS_TIME)return 1;
    if(frame->number==ASTRA_SYS_WRITE)return frame->arg1;
    return 0;
}
