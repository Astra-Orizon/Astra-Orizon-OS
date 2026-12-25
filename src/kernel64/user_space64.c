#include "user_space64.h"
#include <stdlib.h>
#include <string.h>
#include <elf.h>
#include <errno.h>
#define P UINT64_C(1)
#define W UINT64_C(2)
#define U UINT64_C(4)
#define PS UINT64_C(128)
#define NX (UINT64_C(1)<<63)
#define ADDR UINT64_C(0x000ffffffffff000)
#define PAGE 4096u

static uint64_t *table64(user_space64 *s)
{
    if(s->count==USER_TABLE_MAX64)return NULL;
    void *raw=malloc(8191);
    if(!raw)return NULL;
    s->allocation[s->count++]=raw;
    uint64_t *t=(void *)(((uintptr_t)raw+4095)&~(uintptr_t)4095);
    memset(t,0,PAGE);
    return t;
}
void user_space_drop64(user_space64 *s)
{
    for(unsigned i=0;i<s->count;i++)free(s->allocation[i]);
    memset(s,0,sizeof(*s));
}
static int map64(user_space64 *s,uint64_t va,uintptr_t pa,uint64_t flags)
{
    if((va|pa)&4095 || va>=UINT64_C(0x800000000000) ||
       ((uint64_t)pa&~ADDR))return -EINVAL;
    uint64_t *t=s->root;
    for(int shift=39;shift>=21;shift-=9){
        unsigned i=(va>>shift)&511;
        if(!(t[i]&P)){
            uint64_t *n=table64(s);
            if(!n)return -ENOMEM;
            t[i]=(uintptr_t)n|P|W|U;
        }
        if(!(t[i]&U)||(t[i]&PS))return -EACCES;
        t=(void *)(uintptr_t)(t[i]&ADDR);
    }
    unsigned i=(va>>12)&511;
    if(t[i]&P)return -EEXIST;
    t[i]=(uint64_t)pa|flags|P|U;
    return 0;
}
int user_space_build64(user_space64 *s,const uint64_t *kernel,const elf64_image *im)
{
    if(!s||!kernel||!im||!im->stack||!im->count||
       im->count>ELF64_MAX_SEGMENTS)return -EINVAL;
    memset(s,0,sizeof(*s));
    unsigned code_slot=(ELF64_IMAGE_BASE>>39)&511;
    unsigned stack_slot=((ELF64_STACK_TOP-1)>>39)&511;
    if(kernel[code_slot]||kernel[stack_slot])return -EACCES;
    s->root=table64(s);
    if(!s->root){user_space_drop64(s);return -ENOMEM;}
    /* Preserve supervisor mappings without editing the original tables. */
    for(unsigned i=0;i<512;i++)s->root[i]=kernel[i]&~U;
    int rc=-EINVAL;
    for(unsigned i=0;i<im->count;i++){
        const elf64_segment *p=&im->segment[i];
        if(!p->pages||!p->size||(p->va|p->size)&4095||
           p->va<ELF64_IMAGE_BASE||p->va>=ELF64_IMAGE_LIMIT||
           p->size>ELF64_IMAGE_LIMIT-p->va||
           (p->flags&(PF_W|PF_X))==(PF_W|PF_X))goto fail;
        uint64_t flags=(p->flags&PF_W?W:0)|(p->flags&PF_X?0:NX);
        for(uint64_t off=0;off<p->size;off+=PAGE){
            rc=map64(s,p->va+off,(uintptr_t)(p->pages+off),flags);
            if(rc)goto fail;
        }
        rc=-EINVAL;
    }
    for(uint64_t off=0;off<ELF64_STACK_SIZE;off+=PAGE){
        rc=map64(s,ELF64_STACK_TOP-ELF64_STACK_SIZE+off,
                 (uintptr_t)(im->stack+off),W|NX);
        if(rc)goto fail;
    }
    if(!user_translate64(s,im->entry,0,1)||
       !user_translate64(s,im->rsp,1,0)){rc=-EINVAL;goto fail;}
    return 0;
fail:
    user_space_drop64(s);
    return rc;
}
void *user_translate64(const user_space64 *s,uint64_t va,int write,int exec)
{
    if(!s||!s->root||va>=UINT64_C(0x800000000000))return NULL;
    const uint64_t *t=s->root;
    for(int shift=39;shift>=12;shift-=9){
        uint64_t e=t[(va>>shift)&511];
        if((e&(P|U))!=(P|U)||(write&&!(e&W))||(exec&&(e&NX)))
            return NULL;
        if(shift==12)return (void *)(uintptr_t)((e&ADDR)|(va&4095));
        if(e&PS)return NULL;
        t=(const void *)(uintptr_t)(e&ADDR);
    }
    return NULL;
}
int user_range64(const user_space64 *s,uint64_t va,size_t n,int write)
{
    if(n && (va>=UINT64_C(0x800000000000) ||
             n>UINT64_C(0x800000000000)-va))return -EFAULT;
    while(n){
        if(!user_translate64(s,va,write,0))return -EFAULT;
        size_t k=PAGE-(va&4095); if(k>n)k=n;
        va+=k;n-=k;
    }
    return 0;
}
int user_copy64(const user_space64 *s,uint64_t va,void *buffer,size_t n,int to_user)
{
    if(user_range64(s,va,n,to_user))return -EFAULT;
    unsigned char *b=buffer;
    while(n){
        unsigned char *p=user_translate64(s,va,to_user,0);
        size_t k=PAGE-(va&4095);if(k>n)k=n;
        if(to_user)memcpy(p,b,k);else memcpy(b,p,k);
        b+=k;va+=k;n-=k;
    }
    return 0;
}
