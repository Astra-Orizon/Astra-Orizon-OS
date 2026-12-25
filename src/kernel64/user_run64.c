#include "user_run64.h"
#include "user_space64.h"
#include "cpu_tables64.h"
#include "idt64.h"
#include "aevum_abi64.h"
#include "vfs64.h"
#include <errno.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>

extern const uintptr_t exception_vectors64[256];
extern void exception_dispatch64(const void *) __attribute__((noreturn));
extern void user_cpu_activate64(const aevum_descriptor64 *,const aevum_descriptor64 *);
extern void user_enter64(uint64_t,uint64_t,uint64_t);
extern void stdio_bind64(void (*)(const char *));

typedef struct {
    uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rdi,rsi,rbp,rdx,rcx,rbx,rax;
    uint64_t vector,error,rip,cs,flags,rsp,ss;
} user_frame64;
_Static_assert(offsetof(user_frame64,cs)==144,"Trap frame mismatch");
static void (*stage9_flush64)(void);
#include "user_proc64.inc"
static int ready,active;
static unsigned cpu_sep;
/* Stage 9: suspend the entire user session through the ordinary kernel
 * return path. Never switch desktop stacks while on the TSS trap stack. */
static void (*stage9_poll64)(void);
static user_frame64 stage9_frame64;
static int stage9_paused64,stage9_wait64;
static unsigned stage9_quantum64;
extern void user_resume64(uint64_t,const user_frame64 *);
_Static_assert(sizeof(user_frame64)==176,"stage9 frame size");
_Static_assert(offsetof(user_frame64,rip)==136,"stage9 RIP");
_Static_assert(offsetof(user_frame64,rsp)==160,"stage9 RSP");
void user_set_poll64(void (*poll)(void),void (*flush)(void))
{ if(!active){stage9_poll64=poll;stage9_flush64=flush;} }

static uint64_t rdmsr64(unsigned m)
{
    unsigned a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(m));
    return ((uint64_t)d<<32)|a;
}
static void wrmsr64(unsigned m,uint64_t v)
{
    __asm__ volatile("wrmsr"::"c"(m),"a"((unsigned)v),"d"((unsigned)(v>>32)):"memory");
}
static void cpuid64(unsigned n,unsigned *a,unsigned *b,unsigned *c,unsigned *d)
{
    __asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(n),"c"(0));
}
int user_init64(void)
{
    if(ready)return 0;
    uint64_t flags,cr4;
    __asm__ volatile("pushfq; pop %0":"=r"(flags));
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    /* Requires polling, four-level paging, no PCID or CET. */
    if((flags&512)||(cr4&((1ull<<12)|(1ull<<17)|(1ull<<23))))return -ENOTSUP;
    unsigned a,b,c,d;
    cpuid64(0x80000000,&a,&b,&c,&d);
    if(a<0x80000001)return -ENOTSUP;
    cpuid64(0x80000001,&a,&b,&c,&d);
    if(!(d&(1u<<20)))return -ENOTSUP;
    cpuid64(1,&a,&b,&c,&d);
    cpu_sep=d&(1u<<11);
    cpu_tables_prepare64();
    idt_prepare64(exception_vectors64);
    user_cpu_activate64(cpu_gdtr64(),idt_register64());
    ready=1;
    return 0;
}
/* Normalize VFS errno-style failures. */
static long result64(long r){return r==-1?-(errno?errno:EIO):r;}
static long transfer64(int fd,uint64_t ptr,size_t n,int writing)
{
    unsigned char buffer[1024];
    size_t done=0;
    if(n>65536)return -E2BIG;
    if(user_range64(&space,ptr,n,!writing))return -EFAULT;
    while(done<n){
        size_t k=n-done;if(k>sizeof(buffer))k=sizeof(buffer);
        long r;
        errno=0;
        if(writing){
            if(user_copy64(&space,ptr+done,buffer,k,0))return -EFAULT;
            r=vfs_write64(fd,buffer,k);
        }else{
            r=vfs_read64(fd,buffer,k);
            if(r>0 && (size_t)r<=k &&
               user_copy64(&space,ptr+done,buffer,(size_t)r,1))return -EFAULT;
        }
        if(r<0)return done?(long)done:result64(r);
        if((size_t)r>k)return -EIO;
        done+=(size_t)r;
        if((size_t)r<k)break;
    }
    return (long)done;
}
static long open64(uint64_t address,uint64_t flags)
{
    char path[256];
    /* Initial native VFS is read-only; flag zero means read-only. */
    if(flags&(3u|0x100u|0x200u|0x400u|0x2000u))return -EROFS;
    if(flags&~(uint64_t)(AEV_O_NONBLOCK|AEV_O_CLOEXEC))return -EINVAL;
    for(unsigned i=0;i<sizeof(path);i++){
        if(user_copy64(&space,address+i,&path[i],1,0))return -EFAULT;
        if(!path[i]){char full[256];int rc=path64(tasks64[current64].cwd,path,full);if(rc)return rc;errno=0;int fd=vfs_open64(full);if(fd<0)return result64(fd);
            if(flags&AEV_O_NONBLOCK)vfs_fcntl64(fd,AEV_F_SETFL,AEV_O_NONBLOCK);
            if(flags&AEV_O_CLOEXEC)vfs_fcntl64(fd,AEV_F_SETFD,AEV_FD_CLOEXEC);
            return fd;}
    }
    return -ENAMETOOLONG;
}
static int user_trap_dispatch64(user_frame64 *f)
{
    if((f->cs&3)!=3||!active)exception_dispatch64(&f->vector);
    if(f->vector!=0xa0){
        if(f->vector==2||f->vector==8||f->vector==18||f->vector>=32)
            exception_dispatch64(&f->vector);
        result.fault=(unsigned)f->vector;
        result.fault_error=f->error;
        result.status=128+(int)f->vector;
        if(f->vector==14)__asm__ volatile("mov %%cr2,%0":"=r"(result.fault_address));
        return finish_task64(f);
    }
    result.syscalls++;
    long r=-ENOSYS;
    errno=0;
    switch(f->rax){
    case AEVUM_SYS_EXIT:result.status=(int)(f->rdi&255);return finish_task64(f);
    case AEVUM_SYS_GETPID:r=tasks64[current64].pid;break;
    case AEVUM_SYS_GETPPID:r=tasks64[current64].parent;break;
    case AEVUM_SYS_STAT:r=stat_task64(f,0);break;
    case AEVUM_SYS_FSTAT:r=stat_task64(f,1);break;
    case AEVUM_SYS_GETCWD:r=cwd_task64(f,0);break;
    case AEVUM_SYS_CHDIR:r=cwd_task64(f,1);break;
    case AEVUM_SYS_TCGET:r=tty_ioctl64(f,0);break;
    case AEVUM_SYS_TCSET:r=tty_ioctl64(f,1);break;
    case AEVUM_SYS_TCFLUSH:r=tty_ioctl64(f,2);break;
    case AEVUM_SYS_ALARM:r=alarm_task64(f);break;
    case AEVUM_SYS_FCNTL:r=result64(vfs_fcntl64((int)f->rdi,(int)f->rsi,(long)f->rdx));break;
    case AEVUM_SYS_DIRNEXT:r=dir_task64(f);break;
    case AEVUM_SYS_CLOCK:r=clock_task64(f);break;
    case AEVUM_SYS_TIMES:r=times_task64(f);break;
    case AEVUM_SYS_UMASK:r=tasks64[current64].mask;tasks64[current64].mask=f->rdi&0777;break;
    case AEVUM_SYS_SLEEP:{int sw=0;r=sleep_task64(f,&sw);if(sw)return 0;break;}
    case AEVUM_SYS_SIGACTION:r=sigaction_task64(f);break;
    case AEVUM_SYS_SIGMASK:r=sigmask_task64(f);break;
    case AEVUM_SYS_SIGPENDING:r=sigpending_task64(f);break;
    case AEVUM_SYS_KILL:r=kill_task64(f);break;
    case AEVUM_SYS_SIGRETURN:
        r=signal_return64(f);if(!r)return 0;break;
    case AEVUM_SYS_SIGABANDON:r=signal_abandon64(f);break;
    case AEVUM_SYS_FORK:r=fork_task64(f);break;
    case AEVUM_SYS_EXEC:r=exec_task64(f);break;
    case AEVUM_SYS_CONSOLE_READ:r=console_read64(f->rdi,f->rsi);break;
    case AEVUM_SYS_YIELD:{
        int n=ready_task64();
        if(n>=0){
            f->rax=0;tasks64[current64].frame=*f;
            tasks64[current64].state=UREADY;switch_task64((unsigned)n,f);return 0;
        }
        r=0;break;
    }
    case AEVUM_SYS_WAIT:{
        int switched=0;r=wait_task64(f,&switched);
        if(switched)return 0;
        break;
    }
    case AEVUM_SYS_READ:r=vfs_terminal_id64((int)f->rdi)==0?tty_read64(f->rsi,f->rdx):transfer64((int)f->rdi,f->rsi,f->rdx,0);break;
    case AEVUM_SYS_WRITE:r=transfer64((int)f->rdi,f->rsi,f->rdx,1);if(r==-EPIPE)queue_signal64(&tasks64[current64],SIGPIPE);break;
    case AEVUM_SYS_OPEN:r=open64(f->rdi,f->rsi);break;
    case AEVUM_SYS_CLOSE:r=result64(vfs_close64((int)f->rdi));break;
    case AEVUM_SYS_SEEK:r=result64(vfs_seek64((int)f->rdi,(int64_t)f->rsi,(int)f->rdx));break;
    case AEVUM_SYS_DUP:r=result64(vfs_dup64((int)f->rdi));break;
    case AEVUM_SYS_DUP2:r=result64(vfs_dup2_64((int)f->rdi,(int)f->rsi));break;
    case AEVUM_SYS_PIPE:{
        int fd[2];
        if(user_range64(&space,f->rdi,sizeof(fd),1)){r=-EFAULT;break;}
        r=result64(vfs_pipe64(fd));
        if(r>=0){r=user_copy64(&space,f->rdi,fd,sizeof(fd),1);}
        break;
    }
    default:break;
    }
    if(r==-EAGAIN && (f->rax==AEVUM_SYS_READ||f->rax==AEVUM_SYS_WRITE)
       && !(vfs_fcntl64((int)f->rdi,AEV_F_GETFL,0)&AEV_O_NONBLOCK)
       ){
        if(retry_task64(f,0))return 0;
        if(stage9_poll64 && f->rax==AEVUM_SYS_READ &&
           vfs_terminal_id64((int)f->rdi)==0){
            /* Retry INT A0 after desktop has processed input. Preserve
             * syscall registers, rather than returning spurious EAGAIN. */
            f->rip-=2;stage9_wait64=1;return 0;
        }
    }
    f->rax=(uint64_t)r;
    return 0;
}
int user_trap64(user_frame64 *f)
{
    if((f->cs&3)!=3||!active)exception_dispatch64(&f->vector);
    unsigned old=current64;
    uint64_t entered=timer_ticks64();
    tasks64[old].user_ticks+=entered-entry_ticks64;
    fp_save64(tasks64[old].fp);
    int abandon=f->vector==0xa0&&f->rax==AEVUM_SYS_SIGABANDON;
    if(f->vector==0xa0)alarm_poll64();
    int rc=user_trap_dispatch64(f);
    if(!rc&&!abandon)rc=deliver_signals64(f);
    tasks64[old].sys_ticks+=timer_ticks64()-entered;
    if(!rc && stage9_poll64 &&
       (stage9_wait64 || ++stage9_quantum64>=32)){
        stage9_frame64=*f;stage9_paused64=1;
        stage9_wait64=0;stage9_quantum64=0;
        return 1; /* assembly restores kernel CR3 and kernel stack */
    }
    if(!rc){fp_restore64(tasks64[current64].fp);entry_ticks64=timer_ticks64();}
    return rc;
}
int user_run64(const elf64_image *im,user_result64 *out,void (*print)(const char *))
{
    if(!ready||active||!out||!print)return -EINVAL;
    uint64_t cr3,cr0,cr4;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    if((cr0&12)||!(cr4&(1ull<<9)))return -ENOTSUP;
    memset(tasks64,0,sizeof(tasks64));current64=0;nextpid64=2;
    kernel_root64=(const void *)(uintptr_t)(cr3&0x000ffffffffff000ull);
    tasks64[0].im=*im;tasks64[0].pid=1;tasks64[0].state=URUN;
    tasks64[0].cwd[0]='/';tty_reset64();fp_default64(tasks64[0].fp);tasks64[0].mask=022;
    int rc=user_space_build64(&space,kernel_root64,im);
    if(rc)return rc;
    vfs_table64 *old=vfs_current64(),*files=vfs_table_create64();
    if(!files){user_space_drop64(&space);return -ENOMEM;}
    kernel_files64=old;tasks64[0].files=files;
    vfs_table_select64(files);
    stdio_bind64(print);
    if(vfs_terminal_init64()<0){
        vfs_table_select64(old);vfs_table_destroy64(files);user_space_drop64(&space);return -EIO;
    }
    memset(&result,0,sizeof(result));
    result.fault=UINT32_MAX;
    uint64_t efer=rdmsr64(0xc0000080),sep=0;
    if(cpu_sep)sep=rdmsr64(0x174);
    int resume=0;
    stage9_paused64=stage9_wait64=0;stage9_quantum64=0;
    active=1;
    for(;;){
        if(cpu_sep)wrmsr64(0x174,0);
        wrmsr64(0xc0000080,(efer|(1ull<<11))&~1ull);
        __asm__ volatile("mov %0,%%cr0"::"r"(cr0|(1ull<<16)):"memory");
        fp_save64(kernel_fp64);
        __asm__ volatile("mov %0,%%cr4"::"r"((cr4&~((1ull<<16)|(1ull<<18)))|(1ull<<9)|(1ull<<10)):"memory");
        timer_frequency64();if(!epoch_ticks64)epoch_ticks64=timer_ticks64();
        entry_ticks64=timer_ticks64();
        fp_restore64(tasks64[current64].fp);
        stage9_paused64=0;
        if(resume)user_resume64((uintptr_t)space.root,&stage9_frame64);
        else user_enter64((uintptr_t)space.root,im->entry,im->rsp);
        /* user_leave64 has already restored CR3 and the kernel stack. */
        fp_restore64(kernel_fp64);
        __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
        __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
        wrmsr64(0xc0000080,efer);
        if(cpu_sep)wrmsr64(0x174,sep);
        vfs_table_select64(kernel_files64);
        if(!stage9_paused64)break;
        stage9_poll64();
        vfs_table_select64(tasks64[current64].files);
        resume=1;
    }
    active=0;
    *out=tasks64[0].res;
    if(tasks64[0].state!=UZOMBIE)out->status=125;
    vfs_table_select64(kernel_files64);
    for(unsigned i=0;i<USER_TASKS64;i++)release_task64(&tasks64[i]);
    memset(tasks64,0,sizeof(tasks64));current64=0;
    return 0;
}
