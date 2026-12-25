.section .text
.code64
.global _start
.extern kernel64_main

_start:
    cli
    cld

    mov %edi, %r12d

    lea stack_top(%rip), %rsp
    and $-16, %rsp
    xor %rbp, %rbp

    # Clear our page tables.
    lea pml4(%rip), %rdi
    xor %eax, %eax
    mov $33792, %ecx
    rep stosq

    # PML4 -> PDPT
    lea pdpt(%rip), %rax
    or $3, %rax
    mov %rax, pml4(%rip)

    # Install 64 page directories.
    lea pdpt(%rip), %rdi
    lea pd(%rip), %rax
    or $3, %rax
    mov $64, %ecx

map_directories:
    stosq
    add $4096, %rax
    loop map_directories

    # Map 64 GiB using 2 MiB pages.
    lea pd(%rip), %rdi
    mov $0x83, %rax
    mov $32768, %ecx

map_pages:
    stosq
    add $0x200000, %rax
    loop map_pages

    # Activate Aevum OS page tables.
    lea pml4(%rip), %rax
    mov %rax, %cr3

    mov %r12d, %edi
    call kernel64_main

halt:
    cli
    hlt
    jmp halt

.section .bss
.align 4096

pml4:
    .skip 4096

pdpt:
    .skip 4096

pd:
    .skip 262144

.align 16
stack_bottom:
    .skip 1048576
stack_top:

.section .note.GNU-stack,"",@progbits
