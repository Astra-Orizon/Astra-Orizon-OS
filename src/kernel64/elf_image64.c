#include "elf_image64.h"
#include "aevum_abi64.h"
#include <elf.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define PAGE64 4096u
#define MAX_IMAGE64 (16u*1024u*1024u)
#define USER_MIN64 ELF64_IMAGE_BASE

extern int aevum_file_read64(
    const char *, unsigned char **, size_t *);

static unsigned char *alloc_pages64(
    size_t n, void **raw)
{
    *raw=malloc(n+PAGE64-1);

    if(!*raw)return NULL;

    unsigned char *p=(void *)(
        ((uintptr_t)*raw+PAGE64-1)&
        ~(uintptr_t)(PAGE64-1));

    memset(p,0,n);
    return p;
}

void elf64_release64(elf64_image *im)
{
    if(!im)return;

    for(unsigned i=0;i<im->count;i++)
        free(im->segment[i].allocation);

    free(im->stack_allocation);
    memset(im,0,sizeof(*im));
}

/* Output must be a fresh or released image. */

int elf64_load64(const void *file,
                 size_t length,
                 elf64_image *out)
{
    Elf64_Ehdr h;
    elf64_image im={0};

    const unsigned char *bytes=file;

    size_t total=0;

    int error=-ENOEXEC;
    int entry_ok=0;

    if(!out || !file || length<sizeof(h))
        return -EINVAL;

    memcpy(&h,file,sizeof(h));

    if(memcmp(h.e_ident,ELFMAG,SELFMAG) ||
       h.e_ident[EI_OSABI]!=AEVUM_OSABI64 ||
       h.e_ident[EI_ABIVERSION]!=AEVUM_ABI_VERSION64 ||
       h.e_ident[EI_CLASS]!=ELFCLASS64 ||
       h.e_ident[EI_DATA]!=ELFDATA2LSB ||
       h.e_ident[EI_VERSION]!=EV_CURRENT ||
       h.e_version!=EV_CURRENT ||
       h.e_type!=ET_EXEC ||
       h.e_machine!=EM_X86_64 ||
       h.e_ehsize!=sizeof(h) ||
       h.e_phentsize!=sizeof(Elf64_Phdr) ||
       !h.e_phnum || h.e_phnum>128)
        return -ENOEXEC;

    size_t phsize=
        (size_t)h.e_phnum*sizeof(Elf64_Phdr);

    if(h.e_phoff>length ||
       phsize>length-h.e_phoff)
        return -ENOEXEC;

    im.entry=h.e_entry;
    im.phnum=h.e_phnum;

    for(unsigned i=0;i<h.e_phnum;i++){

        Elf64_Phdr p;

        memcpy(&p,
            bytes+h.e_phoff+i*sizeof(p),
            sizeof(p));

        if(p.p_type==PT_INTERP ||
           p.p_type==PT_DYNAMIC ||
           (p.p_type==PT_GNU_STACK &&
            (p.p_flags&PF_X))){
            error=-ENOTSUP;
            goto fail;
        }

        if(p.p_type!=PT_LOAD)continue;

        if(p.p_filesz>p.p_memsz ||
           p.p_offset>length ||
           p.p_filesz>length-p.p_offset)
            goto fail;

        if(!p.p_memsz)continue;

        if(im.count==ELF64_MAX_SEGMENTS ||
           p.p_vaddr<USER_MIN64 ||
           p.p_vaddr>=ELF64_IMAGE_LIMIT ||
           p.p_memsz>ELF64_IMAGE_LIMIT-p.p_vaddr ||
           ((p.p_flags&(PF_W|PF_X))==
                         (PF_W|PF_X)) ||
           ((p.p_offset^p.p_vaddr)&(PAGE64-1)))
            goto fail;

        if(p.p_align>1 &&
           ((p.p_align&(p.p_align-1)) ||
            ((p.p_vaddr^p.p_offset)&
                         (p.p_align-1))))
            goto fail;

        uint64_t va=
            p.p_vaddr&~UINT64_C(4095);

        uint64_t end=
            (p.p_vaddr+p.p_memsz+4095)&
            ~UINT64_C(4095);

        uint64_t n=end-va;

        if(n>MAX_IMAGE64-total){
            error=-E2BIG;
            goto fail;
        }

        for(unsigned j=0;j<im.count;j++){
            elf64_segment *q=&im.segment[j];

            if(va<q->va+q->size && q->va<end)
                goto fail;
        }

        elf64_segment *s=
            &im.segment[im.count++];

        s->va=va;
        s->size=n;
        s->memory_size=p.p_memsz;
        s->file_size=p.p_filesz;
        s->data_offset=p.p_vaddr-va;
        s->flags=p.p_flags;

        s->pages=alloc_pages64(
            (size_t)n,&s->allocation);

        if(!s->pages){
            error=-ENOMEM;
            goto fail;
        }

        memcpy(s->pages+s->data_offset,
               bytes+p.p_offset,
               (size_t)p.p_filesz);

        total+=(size_t)n;

        if((p.p_flags&PF_X) &&
           h.e_entry>=p.p_vaddr &&
           h.e_entry-p.p_vaddr<p.p_filesz)
            entry_ok=1;

        if((p.p_flags&PF_R) &&
           h.e_phoff>=p.p_offset &&
           h.e_phoff-p.p_offset<=p.p_filesz &&
           phsize<=p.p_filesz-
                   (h.e_phoff-p.p_offset))
            im.phdr=
                p.p_vaddr+h.e_phoff-p.p_offset;
    }

    if(!entry_ok || !im.phdr)
        goto fail;

    *out=im;
    return 0;

fail:
    elf64_release64(&im);
    return error;
}

int elf64_load_file64(
    const char *path, elf64_image *out)
{
    unsigned char *file=NULL;
    size_t length=0;

    int rc=aevum_file_read64(
        path,&file,&length);

    if(rc)
        return rc==-1?-ENOENT:
               rc==-3?-E2BIG:-EIO;

    rc=elf64_load64(file,length,out);

    free(file);
    return rc;
}

static int copy_vector64(
    unsigned char *stack,
    size_t *off,
    const char *const *v,
    uint64_t addr[64],
    size_t *count)
{
    *count=0;

    if(!v)return 0;

    while(v[*count]){

        if(*count==64)return -E2BIG;

        size_t n=0;

        while(n<*off && v[*count][n])
            n++;

        if(n==*off)return -E2BIG;

        n++;
        *off-=n;

        memcpy(stack+*off,v[*count],n);

        addr[(*count)++]=
            ELF64_STACK_TOP-ELF64_STACK_SIZE+*off;
    }

    return 0;
}

int elf64_stack64(
    elf64_image *im,
    const char *const *argv,
    const char *const *envp)
{
    if(!im || !im->count || im->stack)
        return -EINVAL;

    uint64_t args[64],env[64];
    size_t ac,ec,off=ELF64_STACK_SIZE;

    void *raw=NULL;

    unsigned char *s=
        alloc_pages64(ELF64_STACK_SIZE,&raw);

    if(!s)return -ENOMEM;

    int rc=copy_vector64(s,&off,argv,args,&ac);

    if(!rc)
        rc=copy_vector64(s,&off,envp,env,&ec);

    if(rc){
        free(raw);
        return rc;
    }

    const uint64_t aux[]={
        AT_PHDR,im->phdr,
        AT_PHENT,sizeof(Elf64_Phdr),
        AT_PHNUM,im->phnum,
        AT_PAGESZ,PAGE64,
        AT_ENTRY,im->entry,
        AT_BASE,0,
        AT_NULL,0
    };

    size_t n=
        (1+ac+1+ec+1)*sizeof(uint64_t)+
        sizeof(aux);

    if(n>off){
        free(raw);
        return -E2BIG;
    }

    off=(off-n)&~(size_t)15;

    uint64_t *w=(void *)(s+off);

    *w++=ac;

    for(size_t i=0;i<ac;i++)
        *w++=args[i];

    *w++=0;

    for(size_t i=0;i<ec;i++)
        *w++=env[i];

    *w++=0;

    memcpy(w,aux,sizeof(aux));

    im->stack_allocation=raw;
    im->stack=s;

    im->rsp=
        ELF64_STACK_TOP-ELF64_STACK_SIZE+off;

    return 0;
}
