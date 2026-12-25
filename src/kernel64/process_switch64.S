.text
.global process_switch64
.type process_switch64,@function

process_switch64:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15

    fxsave64 (%rdx)
    fxrstor64 (%rcx)

    mov %rsp,(%rdi)
    mov %rsi,%rsp

    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp

    ret

.size process_switch64,.-process_switch64
.section .note.GNU-stack,"",@progbits
