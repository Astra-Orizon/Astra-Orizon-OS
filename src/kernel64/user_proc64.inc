/* Included by user_run64.c, which owns the trap frame and CPU transition.
 * Each task owns a separate page table and descriptor table.
 * Fork eagerly duplicates all loaded pages and the user stack.
 */
#include <stdlib.h>
#include <elf.h>
#include "aevum_signal_numbers64.h"
#define USER_TASKS64 8
typedef struct {uint64_t handler,mask,flags,restorer;} user_sigaction64;
enum { UFREE, UREADY, URUN, UWAIT, UZOMBIE };
typedef struct {
    int state,pid,parent,owned;
    elf64_image im;
    user_space64 map;
    user_result64 res;
    user_frame64 frame;
    vfs_table64 *files;
    user_sigaction64 actions[NSIG];
    uint64_t sig_mask,sig_pending,sig_oldmask;
    user_frame64 sig_saved;
    int sig_active,term_signal;
    char cwd[256];uint64_t alarm_ticks;
    unsigned char fp[512] __attribute__((aligned(16)));
    unsigned char sig_fp[512] __attribute__((aligned(16)));
    uint64_t user_ticks,sys_ticks,child_user,child_sys;
    unsigned mask;

} user_task64;
static user_task64 tasks64[USER_TASKS64];
static unsigned current64;
static void fp_default64(unsigned char *p){
    memset(p,0,512);p[0]=0x7f;p[1]=3;p[24]=0x80;p[25]=0x1f;
}
static void fp_save64(void *p){__asm__ volatile("fxsave64 (%0)"::"r"(p):"memory");}
static void fp_restore64(const void *p){__asm__ volatile("fxrstor64 (%0)"::"r"(p):"memory");}
static unsigned char kernel_fp64[512] __attribute__((aligned(16)));

static int nextpid64;
static vfs_table64 *kernel_files64;
static const uint64_t *kernel_root64;
static int (*exec_loader64)(const char *,elf64_image *);
static int (*input64)(void);
#define space (tasks64[current64].map)
#define result (tasks64[current64].res)
static void queue_signal64(user_task64 *,int);
static void signal_exec_reset64(user_task64 *);

void user_set_exec_loader64(int (*loader)(const char *,elf64_image *))
{exec_loader64=loader;}
void user_set_input64(int (*getbyte)(void)){input64=getbyte;}

static unsigned char *copy_pages64(const unsigned char *from,size_t n,void **raw)
{
    *raw=malloc(n+4095);
    if(!*raw)return NULL;
    unsigned char *p=(void *)(((uintptr_t)*raw+4095)&~(uintptr_t)4095);
    memcpy(p,from,n);
    return p;
}
static int clone_image64(elf64_image *d,const elf64_image *s)
{
    *d=*s;d->count=0;d->stack=NULL;d->stack_allocation=NULL;
    for(unsigned i=0;i<s->count;i++){
        elf64_segment *q=&d->segment[d->count++];
        *q=s->segment[i];q->allocation=NULL;q->pages=NULL;
        q->pages=copy_pages64(s->segment[i].pages,q->size,&q->allocation);
        if(!q->pages)goto fail;
    }
    d->stack=copy_pages64(s->stack,ELF64_STACK_SIZE,&d->stack_allocation);
    if(!d->stack)goto fail;
    return 0;
fail:elf64_release64(d);return -ENOMEM;
}
static void release_task64(user_task64 *t)
{
    if(t->files){vfs_table_destroy64(t->files);t->files=NULL;}
    user_space_drop64(&t->map);
    if(t->owned)elf64_release64(&t->im);
    t->owned=0;
}
static int ready_task64(void)
{
    for(unsigned k=1;k<USER_TASKS64;k++){
        unsigned n=(current64+k)%USER_TASKS64;
        if(tasks64[n].state==UREADY)return (int)n;
    }
    return -1;
}
static void switch_task64(unsigned n,user_frame64 *f)
{
    current64=n;
    tasks64[n].state=URUN;
    vfs_table_select64(tasks64[n].files);
    __asm__ volatile("mov %0,%%cr3"::"r"((uintptr_t)space.root):"memory");
    *f=tasks64[n].frame;
}
static long fork_task64(user_frame64 *f)
{
    unsigned n;
    for(n=1;n<USER_TASKS64;n++)if(tasks64[n].state==UFREE)break;
    if(n==USER_TASKS64)return -EAGAIN;
    user_task64 *p=&tasks64[current64],*c=&tasks64[n];
    memset(c,0,sizeof(*c));
    int rc=clone_image64(&c->im,&p->im);
    if(rc)return rc;
    c->owned=1;
    rc=user_space_build64(&c->map,kernel_root64,&c->im);
    if(rc){release_task64(c);return rc;}
    c->files=vfs_table_clone64(p->files);
    if(!c->files){release_task64(c);return -ENOMEM;}
    c->frame=*f;c->frame.rax=0;
    memcpy(c->actions,p->actions,sizeof(c->actions));
    memcpy(c->cwd,p->cwd,sizeof(c->cwd));
    memcpy(c->fp,p->fp,512);memcpy(c->sig_fp,p->sig_fp,512);c->mask=p->mask;
    c->sig_mask=p->sig_mask;c->sig_active=p->sig_active;
    c->sig_oldmask=p->sig_oldmask;c->sig_saved=p->sig_saved;
    c->pid=nextpid64++;c->parent=p->pid;
    c->res.fault=UINT32_MAX;c->state=UREADY;
    return c->pid;
}
/* Re-enter the exact INT imm8 instruction after a cooperative wait. */
static int retry_task64(user_frame64 *f,int waiting)
{
    int n=ready_task64();
    if(n<0)return 0;
    user_task64 *p=&tasks64[current64];
    p->frame=*f;p->frame.rip-=2;
    p->state=waiting?UWAIT:UREADY;
    switch_task64((unsigned)n,f);
    return 1;
}
static int finish_task64(user_frame64 *f)
{
    unsigned old=current64;
    user_task64 *p=&tasks64[old];
    p->state=UZOMBIE;
    for(unsigned i=0;i<USER_TASKS64;i++){
        if(tasks64[i].state!=UFREE&&tasks64[i].state!=UZOMBIE&&tasks64[i].pid==p->parent)
            queue_signal64(&tasks64[i],SIGCHLD);
        if(tasks64[i].state==UWAIT && tasks64[i].pid==p->parent)tasks64[i].state=UREADY;
        if(tasks64[i].state!=UFREE && tasks64[i].parent==p->pid)
            tasks64[i].parent=old?tasks64[0].pid:0;
    }
    int n=ready_task64();
    if(n<0)return 1; /* user_leave64 restores the original kernel CR3 */
    switch_task64((unsigned)n,f);
    release_task64(p); /* after switching away from its page tables and VFS */
    return 0;
}
static long wait_task64(user_frame64 *f,int *switched)
{
    int want=(int)f->rdi,options=(int)f->rdx,found=0;
    if((want<=0&&want!=-1)||(options&~1))return -EINVAL;
    if(f->rsi&&user_range64(&space,f->rsi,sizeof(int),1))return -EFAULT;
    for(unsigned i=1;i<USER_TASKS64;i++){
        user_task64 *c=&tasks64[i];
        if(c->state==UFREE||c->parent!=tasks64[current64].pid||(want!=-1&&c->pid!=want))continue;
        found=1;
        if(c->state==UZOMBIE){
            int status=c->term_signal?c->term_signal:c->res.fault==UINT32_MAX?(c->res.status&255)<<8:((c->res.fault==6)?4:(c->res.fault==14||c->res.fault==13)?11:6);
            if(f->rsi&&user_copy64(&space,f->rsi,&status,sizeof(status),1))return -EFAULT;
            tasks64[current64].child_user+=c->user_ticks+c->child_user;
            tasks64[current64].child_sys+=c->sys_ticks+c->child_sys;
            int pid=c->pid;release_task64(c);memset(c,0,sizeof(*c));return pid;
        }
    }
    if(!found)return -ECHILD;
    if(options&1)return 0;
    if(!retry_task64(f,1))return -EDEADLK;
    *switched=1;return 0;
}
static int user_string64(uint64_t address,char *s,size_t cap)
{
    for(size_t i=0;i<cap;i++){
        if(user_copy64(&space,address+i,s+i,1,0))return -EFAULT;
        if(!s[i])return 0;
    }
    return -E2BIG;
}
static int user_vector64(uint64_t va,char *storage,const char **vec)
{
    if(!va){vec[0]=NULL;return 0;}
    for(unsigned i=0;i<32;i++){
        uint64_t a;
        if(user_copy64(&space,va+8*i,&a,8,0))return -EFAULT;
        if(!a){vec[i]=NULL;return 0;}
        int rc=user_string64(a,storage+256*i,256);
        if(rc)return rc;
        vec[i]=storage+256*i;
    }
    return -E2BIG;
}
static int path64(const char *,const char *,char [256]);
static long exec_task64(user_frame64 *f)
{
    char path[256],args[32*256],env[32*256];
    const char *argv[32],*envp[32];
    int rc=user_string64(f->rdi,path,sizeof(path));
    if(!rc)rc=user_vector64(f->rsi,args,argv);
    if(!rc)rc=user_vector64(f->rdx,env,envp);
    if(rc)return rc;
    char full[256];rc=path64(tasks64[current64].cwd,path,full);
    if(rc)return rc;
    elf64_image im={0};user_space64 map={0};
    rc=exec_loader64?exec_loader64(full+1,&im):elf64_load_file64(full,&im);
    if(!rc)rc=elf64_stack64(&im,argv,envp);
    if(!rc)rc=user_space_build64(&map,kernel_root64,&im);
    if(rc){user_space_drop64(&map);elf64_release64(&im);return rc;}
    user_task64 *p=&tasks64[current64];
    __asm__ volatile("mov %0,%%cr3"::"r"((uintptr_t)map.root):"memory");
    user_space_drop64(&p->map);
    if(p->owned)elf64_release64(&p->im);
    p->im=im;p->map=map;p->owned=1;
    signal_exec_reset64(p);
    fp_default64(p->fp);vfs_cloexec64();
    memset(f,0,sizeof(*f));
    f->rip=im.entry;f->rsp=im.rsp;f->cs=0x23;f->ss=0x1b;f->flags=2;
    return 0;
}
static long console_read64(uint64_t va,size_t n)
{
    if(!n)return 0;
    if(user_range64(&space,va,1,1))return -EFAULT;
    int c=-1;
    if(input64)c=input64();
    else {
        unsigned char st;
        __asm__ volatile("inb %1,%0":"=a"(st):"Nd"((uint16_t)0x3fd));
        if(st&1){__asm__ volatile("inb %1,%0":"=a"(st):"Nd"((uint16_t)0x3f8));c=st;}
    }
    if(c<0)return -EAGAIN;
    unsigned char ch=(unsigned char)c;
    return user_copy64(&space,va,&ch,1,1)?-EFAULT:1;
}

#include "user_signal64.inc"
#include "user_io64.inc"
#include "user_stage4.inc"
