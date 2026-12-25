
.section .text
.code64
.global enter_kernel64

enter_kernel64:
    cli
    cld
    mov %edx, %edi
    jmp *%rcx

.section .note.GNU-stack,"",@progbits
