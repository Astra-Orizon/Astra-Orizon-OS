/* Native AevumOS ABI v1: RAX=call, RDI/RSI/RDX=args, RAX=result.
 * DPL3 interrupt vector A0. No foreign syscall entry instruction. */
.section .text
.global _start
_start:
#if CASE == 0
    mov $0xa002,%eax
    mov $1,%edi
    lea msg(%rip),%rsi
    mov $msg_len,%edx
    int $0xa0
    cmp $msg_len,%rax
    jne fail
    xor %edi,%edi
#elif CASE == 1
    ud2
#elif CASE == 2
    movabs $0x10000000,%rax
    mov (%rax),%rax
    jmp fail
#elif CASE == 3
    movb $0,_start(%rip)
    jmp fail
#elif CASE == 4
    sub $16,%rsp
    movb $0xc3,(%rsp)
    jmp *%rsp
#elif CASE == 5
    mov $0xa002,%eax
    mov $1,%edi
    movabs $0x10000000,%rsi
    mov $1,%edx
    int $0xa0
    cmp $-14,%rax
    jne fail
    mov $0xafff,%eax
    int $0xa0
    cmp $-38,%rax
    jne fail
    mov $42,%edi
#elif CASE == 6
    /* The kernel must reject direct application port I/O. */
    inb $0x80,%al
    jmp fail
#elif CASE == 7
    /* Verify initial argc and a real writable data/BSS page. */
    cmpq $1,(%rsp)
    jne fail
    movq $0x1234,scratch(%rip)
    cmpq $0x1234,scratch(%rip)
    jne fail
    xor %edi,%edi
#elif CASE == 8
    /* Exercise native PIPE, WRITE, READ, CLOSE, not a host pipe. */
    sub $32,%rsp
    mov $0xa008,%eax
    mov %rsp,%rdi
    int $0xa0
    test %rax,%rax
    jne fail
    mov $0xa002,%eax
    mov 4(%rsp),%edi
    lea payload(%rip),%rsi
    mov $4,%edx
    int $0xa0
    cmp $4,%rax
    jne fail
    mov $0xa001,%eax
    mov (%rsp),%edi
    lea 8(%rsp),%rsi
    mov $4,%edx
    int $0xa0
    cmp $4,%rax
    jne fail
    cmpl $0x12345678,8(%rsp)
    jne fail
    mov $0xa004,%eax
    mov 4(%rsp),%edi
    int $0xa0
    test %rax,%rax
    jne fail
    mov $0xa001,%eax
    mov (%rsp),%edi
    lea 8(%rsp),%rsi
    mov $4,%edx
    int $0xa0
    test %rax,%rax
    jne fail
    mov $0xa004,%eax
    mov (%rsp),%edi
    int $0xa0
    test %rax,%rax
    jne fail
    xor %edi,%edi
#elif CASE == 9
    /* A foreign fast syscall instruction must not reach firmware. */
    syscall
    jmp fail
#else
#error Unknown case
#endif
    jmp done
fail:
    mov $99,%edi
done:
    mov $0xa000,%eax
    int $0xa0
    ud2
.section .rodata
msg: .ascii "Hello from native AevumOS!\n"
.set msg_len,.-msg
payload: .long 0x12345678
.section .bss
.balign 8
scratch: .skip 8
.section .note.GNU-stack,"",@progbits
