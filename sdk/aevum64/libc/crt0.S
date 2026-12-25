.text
.global _start
_start:
    xor %ebp,%ebp
    mov (%rsp),%rdi
    lea 8(%rsp),%rsi
    lea 16(%rsp,%rdi,8),%rdx
    and $-16,%rsp
    call aevum_start
    ud2
.global setjmp
setjmp:
    mov %rbx,0(%rdi)
    mov %rbp,8(%rdi)
    mov %r12,16(%rdi)
    mov %r13,24(%rdi)
    mov %r14,32(%rdi)
    mov %r15,40(%rdi)
    lea 8(%rsp),%rax
    mov %rax,48(%rdi)
    mov (%rsp),%rax
    mov %rax,56(%rdi)
    stmxcsr 64(%rdi)
    fnstcw 68(%rdi)
    xor %eax,%eax
    ret
.global longjmp
longjmp:
    mov %esi,%eax
    test %eax,%eax
    jne 1f
    inc %eax
1:  ldmxcsr 64(%rdi)
    fldcw 68(%rdi)
    mov 0(%rdi),%rbx
    mov 8(%rdi),%rbp
    mov 16(%rdi),%r12
    mov 24(%rdi),%r13
    mov 32(%rdi),%r14
    mov 40(%rdi),%r15
    mov 48(%rdi),%rsp
    jmp *56(%rdi)
.section .text.aevum_sigrestorer,"ax",@progbits
.global aevum_sigrestorer
aevum_sigrestorer:
    mov $0xa013,%eax
    int $0xa0
    ud2
.section .text.sigsetjmp,"ax",@progbits
.global sigsetjmp
sigsetjmp:
    push %rdi
    call aevum_sigsave
    pop %rdi
    jmp setjmp
.section .note.GNU-stack,"",@progbits
