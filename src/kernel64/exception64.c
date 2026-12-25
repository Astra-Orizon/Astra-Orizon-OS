#include <stdint.h>

typedef struct {
    uint64_t vector;
    uint64_t error;
    uint64_t rip;
    uint64_t cs;
    uint64_t flags;
} exception_frame64;

static void serial_char64(unsigned char c)
{
    unsigned char status;

    for(unsigned i=0;i<100000;i++){
        __asm__ volatile(
            "inb %1,%0"
            :"=a"(status)
            :"Nd"((uint16_t)0x3fd));

        if(status&0x20){
            __asm__ volatile(
                "outb %0,%1"
                ::"a"(c),"Nd"((uint16_t)0x3f8));
            return;
        }
    }
}

static void serial_text64(const char *s)
{
    while(*s)serial_char64(*s++);
}

static void serial_hex64(uint64_t value)
{
    const char digits[]="0123456789ABCDEF";

    serial_text64("0x");

    for(int i=60;i>=0;i-=4)
        serial_char64(digits[(value>>i)&15]);
}

__attribute__((noreturn))
void exception_dispatch64(const exception_frame64 *f)
{
    serial_text64("\r\n[AEVUM CPU EXCEPTION]\r\n");

    serial_text64("Vector: ");
    serial_hex64(f->vector);

    serial_text64("\r\nError: ");
    serial_hex64(f->error);

    serial_text64("\r\nRIP: ");
    serial_hex64(f->rip);

    serial_text64("\r\nPrivilege: ");
    serial_hex64(f->cs&3);

    if(f->vector==14){
        uint64_t address;

        __asm__ volatile(
            "mov %%cr2,%0":"=r"(address));

        serial_text64("\r\nFault address: ");
        serial_hex64(address);
    }

    serial_text64("\r\nCPU halted.\r\n");

    for(;;)
        __asm__ volatile("cli; hlt");
}
