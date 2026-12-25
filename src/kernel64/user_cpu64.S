.section .text
.code64
.global user_cpu_activate64
.type user_cpu_activate64,@function
user_cpu_activate64:
    cli
    lgdt (%rdi)
    pushq $0x08
    lea 1f(%rip),%rax
    pushq %rax
    lretq
1:
    mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    xor %eax,%eax
    mov %ax,%fs
    mov %ax,%gs
    mov $0x28,%ax
    ltr %ax
    lidt (%rsi)
    ret

/* rdi=application CR3, rsi=entry address, rdx=initial user RSP. */
.global user_enter64
.type user_enter64,@function
user_enter64:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp,user_saved_rsp64(%rip)
    mov %cr3,%rax
    mov %rax,user_saved_cr364(%rip)
    mov %rdi,%cr3
    pushq $0x1b
    pushq %rdx
    pushq $2
    pushq $0x23
    pushq %rsi
    mov $0x1b,%ax
    mov %ax,%ds
    mov %ax,%es
    /* No application FPU/SIMD access until context support exists. */
    mov %cr0,%rax
    and $-9,%rax
    mov %rax,%cr0
    xor %eax,%eax
    xor %ebx,%ebx
    xor %ecx,%ecx
    xor %edx,%edx
    xor %esi,%esi
    xor %edi,%edi
    xor %ebp,%ebp
    xor %r8d,%r8d
    xor %r9d,%r9d
    xor %r10d,%r10d
    xor %r11d,%r11d
    xor %r12d,%r12d
    xor %r13d,%r13d
    xor %r14d,%r14d
    xor %r15d,%r15d
    iretq

/* rdi = application CR3; rsi = saved supervisor-only trap frame. */
.global user_resume64
.type user_resume64,@function
user_resume64:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp,user_saved_rsp64(%rip)
    mov %cr3,%rax
    mov %rax,user_saved_cr364(%rip)
    mov %rdi,%cr3
    pushq 168(%rsi)
    pushq 160(%rsi)
    pushq 152(%rsi)
    pushq 144(%rsi)
    pushq 136(%rsi)
    mov $0x1b,%ax
    mov %ax,%ds
    mov %ax,%es
    mov 0(%rsi),%r15
    mov 8(%rsi),%r14
    mov 16(%rsi),%r13
    mov 24(%rsi),%r12
    mov 32(%rsi),%r11
    mov 40(%rsi),%r10
    mov 48(%rsi),%r9
    mov 56(%rsi),%r8
    mov 64(%rsi),%rdi
    mov 80(%rsi),%rbp
    mov 88(%rsi),%rdx
    mov 96(%rsi),%rcx
    mov 104(%rsi),%rbx
    mov 112(%rsi),%rax
    mov 72(%rsi),%rsi
    iretq

.global user_leave64
.type user_leave64,@function
user_leave64:
    cli
    clts
    mov user_saved_cr364(%rip),%rax
    mov %rax,%cr3
    mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    xor %eax,%eax
    mov %ax,%fs
    mov %ax,%gs
    mov user_saved_rsp64(%rip),%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
.section .bss
.align 8
user_saved_rsp64: .skip 8
user_saved_cr364: .skip 8
.section .note.GNU-stack,"",@progbits
