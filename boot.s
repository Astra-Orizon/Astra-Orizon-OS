.set MAGIC, 0x1BADB002
.set FLAGS, 0x00000007
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

/* Multiboot v1 keeps these address-field slots before the video fields.
 * They are zero because FLAGS does not enable the a.out kludge. */
.long 0
.long 0
.long 0
.long 0
.long 0

/* video mode request */
.long 0
.long 640
.long 480
.long 32

.section .text
.global _start
.extern kernel_main

_start:
    cli
    movl $stack_top, %esp
    andl $-16, %esp
    subl $8, %esp
    push %ebx
    push %eax
    call kernel_main

hang:
    cli
    hlt
    jmp hang

.section .bss
.align 16
stack_bottom:
    .skip 65536
stack_top:

.section .note.GNU-stack,"",@progbits
