#include "astra_vm.h"
static unsigned char used[ASTRA_VM_PAGES],perms[ASTRA_VM_PAGES];
static unsigned char page_memory[ASTRA_VM_PAGES*ASTRA_VM_PAGE];
void astra_vm_init(void){for(unsigned int i=0;i<ASTRA_VM_PAGES;i++){used[i]=0;perms[i]=0;}}
unsigned int astra_vm_alloc(unsigned int pages,unsigned int flags){if(!pages||pages>ASTRA_VM_PAGES)return 0;for(unsigned int i=0;i+pages<=ASTRA_VM_PAGES;i++){unsigned int j;for(j=0;j<pages&& !used[i+j];j++);if(j<pages){i+=j;continue;}for(j=0;j<pages;j++){used[i+j]=1;perms[i+j]=(unsigned char)flags;page_memory[(i+j)*ASTRA_VM_PAGE]=0;}return 0x400000u+i*ASTRA_VM_PAGE;}return 0;}
int astra_vm_protect(unsigned int address,unsigned int pages,unsigned int flags){if(address<0x400000u||(address-0x400000u)%ASTRA_VM_PAGE||!pages)return 0;unsigned int i=(address-0x400000u)/ASTRA_VM_PAGE;if(i+pages>ASTRA_VM_PAGES)return 0;for(unsigned int j=0;j<pages;j++)if(!used[i+j])return 0;for(unsigned int j=0;j<pages;j++)perms[i+j]=(unsigned char)flags;return 1;}
int astra_vm_is_valid(unsigned int address,unsigned int length,unsigned int flags){if(!length||address<0x400000u)return 0;unsigned int first=(address-0x400000u)/ASTRA_VM_PAGE,last=(address-0x400000u+length-1)/ASTRA_VM_PAGE;if(last>=ASTRA_VM_PAGES)return 0;for(unsigned int i=first;i<=last;i++)if(!used[i]||(perms[i]&flags)!=flags)return 0;return 1;}
