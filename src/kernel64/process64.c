#include "process64.h"
#include "vfs64.h"
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>

#define PROCESS_MAX 16
#define STACK_SIZE (256*1024)

enum {
    PROC_FREE,
    PROC_READY,
    PROC_RUNNING,
    PROC_EXITED
};

typedef struct {
    int pid;
    int state;
    int status;
    uintptr_t sp;
    void *stack;
    int (*entry)(void *);
    void *arg;
    vfs_table64 *files;
    unsigned char fp[512]
        __attribute__((aligned(16)));
} process64_t;

static process64_t processes[PROCESS_MAX];
static process64_t *current;
static uintptr_t scheduler_sp;
static unsigned char scheduler_fp[512]
    __attribute__((aligned(16)));

static unsigned next_pid=1;
static unsigned cursor;

extern void process_switch64(
    uintptr_t *,uintptr_t,void *,void *
);

int process_pid64(void)
{
    return current?current->pid:0;
}

void process_yield64(void)
{
    if(!current)return;

    if(current->state==PROC_RUNNING)
        current->state=PROC_READY;

    process_switch64(
        &current->sp,scheduler_sp,
        current->fp,scheduler_fp
    );
}

static void process_entry64(void)
    __attribute__((noreturn));

static void process_entry64(void)
{
    current->status=current->entry(current->arg);
    current->state=PROC_EXITED;

    process_yield64();

    __builtin_trap();
}

int process_spawn64(int (*entry)(void *),void *arg)
{
    if(!entry){
        errno=EINVAL;
        return -1;
    }

    process64_t *p=0;

    for(int i=0;i<PROCESS_MAX;i++){
        if(processes[i].state==PROC_FREE){
            p=&processes[i];
            break;
        }
    }

    if(!p || next_pid>2147483647U){
        errno=EAGAIN;
        return -1;
    }

    p->stack=malloc(STACK_SIZE);

    if(!p->stack){
        errno=ENOMEM;
        return -1;
    }

    p->files=vfs_table_clone64(vfs_current64());

    if(!p->files){
        free(p->stack);
        p->stack=0;
        return -1;
    }

    uintptr_t top=
        ((uintptr_t)p->stack+STACK_SIZE)
        & ~(uintptr_t)15;

    uintptr_t *sp=(uintptr_t *)top;

    *--sp=0;
    *--sp=(uintptr_t)process_entry64;

    for(int i=0;i<6;i++)
        *--sp=0;

    __asm__ volatile("fxsave64 %0"
        : "=m"(p->fp));

    p->sp=(uintptr_t)sp;
    p->entry=entry;
    p->arg=arg;
    p->pid=(int)next_pid++;
    p->status=0;
    p->state=PROC_READY;

    return p->pid;
}

int process_step64(void)
{
    if(current){
        errno=EBUSY;
        return -1;
    }

    for(unsigned n=0;n<PROCESS_MAX;n++){
        unsigned i=(cursor+n)%PROCESS_MAX;

        process64_t *p=&processes[i];

        if(p->state!=PROC_READY)
            continue;

        cursor=(i+1)%PROCESS_MAX;

        vfs_table64 *previous=vfs_current64();

        current=p;
        p->state=PROC_RUNNING;

        vfs_table_select64(p->files);

        process_switch64(
            &scheduler_sp,p->sp,
            scheduler_fp,p->fp
        );

        vfs_table_select64(previous);

        current=0;

        if(p->state==PROC_EXITED){
            vfs_table_destroy64(p->files);
            p->files=0;

            free(p->stack);
            p->stack=0;
        }

        return 1;
    }

    return 0;
}

int process_reap64(int pid,int *status)
{
    for(int i=0;i<PROCESS_MAX;i++){
        process64_t *p=&processes[i];

        if(p->state==PROC_FREE || p->pid!=pid)
            continue;

        if(p->state!=PROC_EXITED)
            return 0;

        if(status)*status=p->status;

        p->state=PROC_FREE;

        return 1;
    }

    errno=ESRCH;
    return -1;
}
