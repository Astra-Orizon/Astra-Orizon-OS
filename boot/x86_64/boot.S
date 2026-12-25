.set MAGIC, 0x1BADB002
.set FLAGS, 0x00000003

.section .multiboot,"a"
.align 4
.long MAGIC
.long FLAGS
.long -(MAGIC + FLAGS)

.section .text
.code32
.global _start
.extern kernel64_main

_start:
    cli
    mov $stack_top, %esp
    mov %ebx, boot_info

    mov $pdpt, %eax
    or $3, %eax
    mov %eax, pml4


    xor %ecx, %ecx

map_directories:
    mov %ecx, %eax
    shl $12, %eax
    add $pd, %eax
    or $3, %eax
    mov %eax, pdpt(,%ecx,8)
    inc %ecx
    cmp $64, %ecx
    jne map_directories

    xor %ecx, %ecx

map_pages:
    mov %ecx, %eax
    mov %ecx, %edx
    shl $21, %eax
    shr $11, %edx
    or $0x83, %eax
    mov %eax, pd(,%ecx,8)
    mov %edx, pd+4(,%ecx,8)
    inc %ecx
    cmp $32768, %ecx
    jne map_pages

    mov %cr4, %eax
    or $0x20, %eax
    mov %eax, %cr4

    mov $pml4, %eax
    mov %eax, %cr3

    mov $0xc0000080, %ecx
    rdmsr
    or $0x100, %eax
    wrmsr

    mov %cr0, %eax
    or $0x80000001, %eax
    mov %eax, %cr0

    lgdt gdt_pointer
    ljmp $0x08, $long_mode

.code64
long_mode:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss

    lea stack_top(%rip), %rsp
    and $-16, %rsp
    xor %rbp, %rbp

    mov boot_info(%rip), %edi
    call kernel64_main

halt:
    cli
    hlt
    jmp halt

.align 8
gdt:
    .quad 0
    .quad 0x00af9a000000ffff
    .quad 0x00cf92000000ffff

gdt_end:

gdt_pointer:
    .word gdt_end-gdt-1
    .long gdt

.section .bss
.align 4096
pml4:
    .skip 4096
pdpt:
    .skip 4096
pd:
    .skip 262144

boot_info:
    .skip 4

.align 16
stack_bottom:
    .skip 65536
stack_top:

.section .note.GNU-stack,"",@progbits
