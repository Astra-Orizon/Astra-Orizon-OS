.section .text
.code64
.global enter_kernel32
.type enter_kernel32,@function
enter_kernel32:
    cli
    /* Preserve the Microsoft x64 ABI arguments in legacy registers.  These
     * survive the far return and avoid absolute references after relocation. */
    movl %ecx, %esi
    movl %edx, %edi
    lgdt native_gdtr(%rip)
    leaq compatibility_entry(%rip), %rax
    pushq $0x08
    pushq %rax
    lretq

.code32
compatibility_entry:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    movl %cr0, %eax
    andl $0x7fffffff, %eax
    movl %eax, %cr0
    movl $0xc0000080, %ecx
    rdmsr
    andl $0xfffffeff, %eax
    wrmsr
    movl %cr4, %eax
    andl $0xffffffdf, %eax
    movl %eax, %cr4
    movl $0x2badb002, %eax
    movl %edi, %ebx
    jmpl *%esi

.section .data
.align 8
native_gdt:
    .quad 0x0000000000000000
    .quad 0x00cf9a000000ffff
    .quad 0x00cf92000000ffff
native_gdt_end:
native_gdtr:
    .word native_gdt_end-native_gdt-1
    .quad native_gdt

.section .note.GNU-stack,"",@progbits
