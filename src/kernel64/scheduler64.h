
#ifndef AEVUM_SCHEDULER64_H
#define AEVUM_SCHEDULER64_H

static unsigned long desktop_stack64;
static unsigned long worker_stack64;

static unsigned char task_stack64[256*1024]
    __attribute__((aligned(16)));

static int task_active64;
static int task_running64;
static int task_finished64;

static void (*task_function64)(void);

static unsigned char desktop_fp64[512]
    __attribute__((aligned(16)));

static unsigned char worker_fp64[512]
    __attribute__((aligned(16)));

extern void task_switch64(
    unsigned long *old_stack,
    unsigned long new_stack,
    void *old_fp,
    void *new_fp);

__asm__(
    ".text\n"
    ".global task_switch64\n"
    "task_switch64:\n"
    "push %rbp\n"
    "push %rbx\n"
    "push %r12\n"
    "push %r13\n"
    "push %r14\n"
    "push %r15\n"
    "fxsave64 (%rdx)\n"
    "fxrstor64 (%rcx)\n"
    "mov %rsp,(%rdi)\n"
    "mov %rsi,%rsp\n"
    "pop %r15\n"
    "pop %r14\n"
    "pop %r13\n"
    "pop %r12\n"
    "pop %rbx\n"
    "pop %rbp\n"
    "ret\n"
);

static void task_yield64(void){
    if(!task_running64)return;

    task_running64=0;
    task_switch64(&worker_stack64,desktop_stack64,
        worker_fp64,desktop_fp64);
    task_running64=1;
}

static void task_entry64(void)
    __attribute__((noreturn));

static void task_entry64(void){
    task_function64();

    task_finished64=1;
    task_active64=0;

    task_yield64();

    for(;;)__asm__ volatile("hlt");
}

static int task_start64(void (*fn)(void)){
    if(task_active64)return 0;

    unsigned long *sp=(unsigned long *)
        (task_stack64+sizeof(task_stack64));

    *--sp=0;
    *--sp=(unsigned long)task_entry64;

    for(int i=0;i<6;i++)*--sp=0;

    __asm__ volatile("fxsave64 %0"
        : "=m"(worker_fp64));

    worker_stack64=(unsigned long)sp;
    task_function64=fn;
    task_finished64=0;
    task_active64=1;

    return 1;
}

static void task_step64(void){
    if(!task_active64)return;

    task_running64=1;
    task_switch64(&desktop_stack64,worker_stack64,
        desktop_fp64,worker_fp64);
    task_running64=0;
}

#endif
