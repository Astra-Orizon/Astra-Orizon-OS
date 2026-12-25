#include <signal.h>
#include <setjmp.h>
#include <unistd.h>
#include <aevum.h>
#include <errno.h>
#include <stdint.h>
typedef struct{uint64_t handler,mask,flags,restorer;} wire_action;
extern void aevum_sigrestorer(void);
static int cv(long n){if(n<0){errno=(int)-n;return -1;}return (int)n;}
static int valid(int n){return n>0&&n<NSIG&&n!=16&&n!=30;}
int sigemptyset(sigset_t *s){if(!s){errno=EINVAL;return -1;}*s=0;return 0;}
int sigfillset(sigset_t *s){if(!s){errno=EINVAL;return -1;}*s=UINT64_C(0xfffffffe)&~((UINT64_C(1)<<16)|(UINT64_C(1)<<30));return 0;}
int sigaddset(sigset_t *s,int n){if(!s||!valid(n)){errno=EINVAL;return -1;}*s|=UINT64_C(1)<<n;return 0;}
int sigdelset(sigset_t *s,int n){if(!s||!valid(n)){errno=EINVAL;return -1;}*s&=~(UINT64_C(1)<<n);return 0;}
int sigismember(const sigset_t *s,int n){if(!s||!valid(n)){errno=EINVAL;return -1;}return !!(*s&(UINT64_C(1)<<n));}
int sigaction(int n,const struct sigaction *a,struct sigaction *o)
{
    wire_action in={0},out={0};
    if(a){in.handler=(uintptr_t)a->sa_handler;in.mask=a->sa_mask;in.flags=(unsigned)a->sa_flags;in.restorer=(uintptr_t)aevum_sigrestorer;}
    int r=cv(aevum_call(0xa00f,n,a?(uintptr_t)&in:0,o?(uintptr_t)&out:0));
    if(!r&&o){o->sa_handler=(sighandler_t)(uintptr_t)out.handler;o->sa_mask=out.mask;o->sa_flags=(int)out.flags;}
    return r;
}
int sigprocmask(int how,const sigset_t *s,sigset_t *o){return cv(aevum_call(0xa010,how,(uintptr_t)s,(uintptr_t)o));}
int sigpending(sigset_t *s){return cv(aevum_call(0xa011,(uintptr_t)s,0,0));}
int kill(pid_t p,int n){return cv(aevum_call(0xa012,p,n,0));}
int raise(int n){return kill(getpid(),n);}
sighandler_t signal(int n,sighandler_t h)
{
    struct sigaction a={h,0,SA_RESTART},o={0};
    return sigaction(n,&a,&o)<0?SIG_ERR:o.sa_handler;
}
pid_t getppid(void){return cv(aevum_call(0xa015,0,0,0));}
void aevum_sigsave(sigjmp_buf env,int save)
{
    env[0].save=!!save;env[0].mask=0;
    if(save&&sigprocmask(SIG_SETMASK,0,&env[0].mask))env[0].save=0;
}
void siglongjmp(sigjmp_buf env,int value)
{
    aevum_call(0xa014,env[0].mask,env[0].save,0);
    longjmp(env[0].regs,value);
}
