#ifndef ASTRA_VM_H
#define ASTRA_VM_H
#define ASTRA_VM_PAGE 4096u
#define ASTRA_VM_PAGES 2048u
#define ASTRA_VM_READ 1u
#define ASTRA_VM_WRITE 2u
#define ASTRA_VM_EXEC 4u
void astra_vm_init(void);
unsigned int astra_vm_alloc(unsigned int pages,unsigned int flags);
int astra_vm_protect(unsigned int address,unsigned int pages,unsigned int flags);
int astra_vm_is_valid(unsigned int address,unsigned int length,unsigned int flags);
#endif
