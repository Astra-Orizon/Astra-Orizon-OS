#include "astra_chromium_platform.h"
#include "../kernel/astra_vm.h"

#define ASTRA_CHROMIUM_IPC_SLOTS 16u
#define ASTRA_CHROMIUM_IPC_BYTES 128u
typedef struct { unsigned int source,target,length; unsigned char data[ASTRA_CHROMIUM_IPC_BYTES]; } ipc_slot_t;
static ipc_slot_t ipc_queue[ASTRA_CHROMIUM_IPC_SLOTS];
static unsigned int ipc_head,ipc_tail;
typedef struct { char origin[64],key[48],value[128]; unsigned char used; } storage_entry_t;
static storage_entry_t storage[16];
static int pseq(const char *a,const char *b){unsigned int i=0;while(a[i]&&b[i]&&a[i]==b[i])i++;return a[i]==b[i];}
static void pscpy(char *out,const char *in,unsigned int max){unsigned int i=0;if(!max)return;while(in[i]&&i+1<max){out[i]=in[i];i++;}out[i]=0;}

static void *platform_allocate(unsigned int bytes, unsigned int writable){
    unsigned int pages=(bytes+ASTRA_VM_PAGE-1u)/ASTRA_VM_PAGE;
    return (void *)astra_vm_alloc(pages, writable ? ASTRA_VM_WRITE : ASTRA_VM_READ);
}

static unsigned int platform_milliseconds(void){
    volatile unsigned int *ticks=(volatile unsigned int *)0x046C;
    return *ticks * 55u;
}

static int platform_spawn(const unsigned char *image, unsigned int length,
                          unsigned int role, const char *site,
                          astra_process_t *out){
    return astra_process_spawn_role(image,length,role,site,out);
}

static int platform_send(unsigned int source, unsigned int target, const void *data, unsigned int length){
    if(!data||!length||length>ASTRA_CHROMIUM_IPC_BYTES||((ipc_tail+1u)%ASTRA_CHROMIUM_IPC_SLOTS)==ipc_head)return 0;
    ipc_slot_t *slot=&ipc_queue[ipc_tail];slot->source=source;slot->target=target;slot->length=length;
    for(unsigned int i=0;i<length;i++)slot->data[i]=((const unsigned char *)data)[i];
    ipc_tail=(ipc_tail+1u)%ASTRA_CHROMIUM_IPC_SLOTS;return 1;
}

static int platform_receive(unsigned int target, void *data, unsigned int capacity, unsigned int *source){
    if(!data||!capacity||ipc_head==ipc_tail)return 0;
    ipc_slot_t *slot=&ipc_queue[ipc_head];if(slot->target!=target)return 0;if(slot->length>capacity)return -1;
    for(unsigned int i=0;i<slot->length;i++)((unsigned char *)data)[i]=slot->data[i];
    if(source)*source=slot->source;unsigned int length=slot->length;ipc_head=(ipc_head+1u)%ASTRA_CHROMIUM_IPC_SLOTS;return (int)length;
}

static int platform_create_surface(unsigned int width, unsigned int height, astra_chromium_surface_t *surface){
    if(!width||!height||!surface||width>2048u||height>2048u)return 0;
    unsigned int stride=width*4u, bytes=stride*height, pages=(bytes+ASTRA_VM_PAGE-1u)/ASTRA_VM_PAGE;
    unsigned int address=astra_vm_alloc(pages,ASTRA_VM_READ|ASTRA_VM_WRITE);
    if(!address)return 0;
    surface->address=address;surface->width=width;surface->height=height;surface->stride=stride;return 1;
}

static int platform_storage_set(const char *origin, const char *key, const char *value){
    if(!origin||!key||!value||!origin[0]||!key[0])return 0;
    unsigned int slot=16;
    for(unsigned int i=0;i<16;i++)if(storage[i].used&&pseq(storage[i].origin,origin)&&pseq(storage[i].key,key)){slot=i;break;}
    if(slot==16)for(unsigned int i=0;i<16;i++)if(!storage[i].used){slot=i;break;}
    if(slot==16)return 0;
    storage_entry_t *entry=&storage[slot];entry->used=1;pscpy(entry->origin,origin,sizeof(entry->origin));pscpy(entry->key,key,sizeof(entry->key));pscpy(entry->value,value,sizeof(entry->value));return 1;
}

static int platform_storage_get(const char *origin, const char *key, char *value, unsigned int capacity){
    if(!origin||!key||!value||!capacity)return 0;
    for(unsigned int i=0;i<16;i++)if(storage[i].used&&pseq(storage[i].origin,origin)&&pseq(storage[i].key,key)){pscpy(value,storage[i].value,capacity);return 1;}
    value[0]=0;return 0;
}

int astra_chromium_platform_init(astra_chromium_platform_t *platform){
    if(!platform)return 0;
    platform->allocate=platform_allocate;
    platform->milliseconds=platform_milliseconds;
    platform->spawn=platform_spawn;
    platform->send=platform_send;
    platform->receive=platform_receive;
    platform->create_surface=platform_create_surface;
    platform->storage_set=platform_storage_set;
    platform->storage_get=platform_storage_get;
    ipc_head=ipc_tail=0;
    return 1;
}
