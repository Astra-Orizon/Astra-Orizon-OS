/* AevumOS conventional signals, delivered at native kernel boundaries.
 * One active handler per task; no timer/IRQ delivery or job-control stops.
 * Saved register frames live in kernel memory, never in writable user memory.
 */
#define SMASK64 UINT64_C(0xfffffffe)
#define SIGBIT64(n) (UINT64_C(1)<<(n))
#define UNBLOCKABLE64 (SIGBIT64(SIGKILL)|SIGBIT64(SIGSTOP))
#define SA_RESTART64 1u
#define SA_RESETHAND64 2u
#define SA_NOCLDSTOP64 4u
static uint64_t filter_mask64(uint64_t v){return v&SMASK64&~UNBLOCKABLE64;}
static int valid_signal64(int n)
{
    return n>0&&n<NSIG&&n!=16&&n!=30;
}
static int stop_signal64(int n)
{
    return n==SIGSTOP||n==SIGCONT||n==SIGTSTP||n==SIGTTIN||n==SIGTTOU;
}
static int default_ignored64(int n)
{
    return n==SIGCHLD||n==SIGURG||n==SIGWINCH;
}
static int ignored_signal64(const user_task64 *p,int n)
{
    return p->actions[n].handler==1||
           (!p->actions[n].handler&&default_ignored64(n));
}
static void queue_signal64(user_task64 *p,int n)
{
    if(ignored_signal64(p,n))return;
    p->sig_pending|=SIGBIT64(n);
    if(p->state==UWAIT && (!(p->sig_mask&SIGBIT64(n))||n==SIGKILL)){
        p->state=UREADY;
        /* wait saved a frame at INT A0. An interrupting handler without
           SA_RESTART returns EINTR instead of replaying that wait. */
        if(n!=SIGKILL&&p->actions[n].handler>1&&
           !(p->actions[n].flags&SA_RESTART64)){
            p->frame.rip+=2;p->frame.rax=(uint64_t)(long)-EINTR;
        }
    }
}
static long sigaction_task64(user_frame64 *f)
{
    int n=(int)f->rdi;
    if(f->rdi!=(uint64_t)n||!valid_signal64(n))return -EINVAL;
    user_task64 *p=&tasks64[current64];
    user_sigaction64 next=p->actions[n];
    if(f->rsi){
        if(n==SIGKILL||n==SIGSTOP)return -EINVAL;
        if(user_copy64(&space,f->rsi,&next,sizeof(next),0))return -EFAULT;
        if(next.flags&~(uint64_t)(SA_RESTART64|SA_RESETHAND64|SA_NOCLDSTOP64))return -ENOTSUP;
        if(next.handler>1&&(!user_translate64(&space,next.handler,0,1)||
                             !user_translate64(&space,next.restorer,0,1)))return -EFAULT;
        next.mask=filter_mask64(next.mask);
    }
    if(f->rdx&&user_copy64(&space,f->rdx,&p->actions[n],sizeof(next),1))return -EFAULT;
    if(f->rsi){
        p->actions[n]=next;
        if(ignored_signal64(p,n))p->sig_pending&=~SIGBIT64(n);
    }
    return 0;
}
static long sigmask_task64(user_frame64 *f)
{
    user_task64 *p=&tasks64[current64];
    uint64_t old=p->sig_mask,next=0;
    if(f->rsi){
        if(f->rdi>2)return -EINVAL;
        if(user_copy64(&space,f->rsi,&next,8,0))return -EFAULT;
    }
    if(f->rdx&&user_copy64(&space,f->rdx,&old,8,1))return -EFAULT;
    if(f->rsi){
        if(f->rdi==0)next=old|next;
        else if(f->rdi==1)next=old&~next;
        p->sig_mask=filter_mask64(next);
    }
    return 0;
}
static long sigpending_task64(user_frame64 *f)
{
    uint64_t pending=tasks64[current64].sig_pending&tasks64[current64].sig_mask;
    return user_copy64(&space,f->rdi,&pending,8,1);
}
static long kill_task64(user_frame64 *f)
{
    int pid=(int)f->rdi,n=(int)f->rsi;
    if(f->rdi!=(uint64_t)(int64_t)pid||f->rsi!=(uint64_t)(int64_t)n)return -EINVAL;
    if(pid<=0)return -ENOTSUP; /* no process groups */
    if(n&&!valid_signal64(n))return -EINVAL;
    if(stop_signal64(n))return -ENOTSUP;
    for(unsigned i=0;i<USER_TASKS64;i++){
        user_task64 *p=&tasks64[i];
        if(p->state==UFREE||p->pid!=pid)continue;
        if(n&&p->state!=UZOMBIE)queue_signal64(p,n);
        return 0;
    }
    return -ESRCH;
}
static int signal_return64(user_frame64 *f)
{
    user_task64 *p=&tasks64[current64];
    if(!p->sig_active)return -EINVAL;
    memcpy(p->fp,p->sig_fp,512);
    *f=p->sig_saved;p->sig_mask=p->sig_oldmask;p->sig_active=0;
    return 0;
}
static long signal_abandon64(user_frame64 *f)
{
    user_task64 *p=&tasks64[current64];
    if(f->rsi)p->sig_mask=filter_mask64(f->rdi);
    p->sig_active=0;
    return 0;
}
static void signal_exec_reset64(user_task64 *p)
{
    for(int i=1;i<NSIG;i++)if(p->actions[i].handler!=1)
        memset(&p->actions[i],0,sizeof(p->actions[i]));
    p->sig_active=0;
}
/* Called AFTER dispatch, including after cooperative task switches.
 * Return 1 only when the entire job must return to the kernel. */
static int deliver_signals64(user_frame64 *f)
{
    for(;;){
        user_task64 *p=&tasks64[current64];
        uint64_t available=p->sig_pending&~p->sig_mask;
        if(p->sig_active)available&=SIGBIT64(SIGKILL);
        if(!available)return 0;
        int n=(available&SIGBIT64(SIGKILL))?SIGKILL:1;while(n<NSIG&&!(available&SIGBIT64(n)))n++;
        if(n==NSIG)return 0;
        p->sig_pending&=~SIGBIT64(n);
        user_sigaction64 a=p->actions[n];
        if(ignored_signal64(p,n))continue;
        if(a.handler>1&&n!=SIGKILL){
            uint64_t sp=f->rsp>=144?((f->rsp-128)&~UINT64_C(15))-8:0;
            if(sp&&user_translate64(&space,a.handler,0,1)&&
               user_translate64(&space,a.restorer,0,1)&&
               !user_copy64(&space,sp,&a.restorer,8,1)){
                memcpy(p->sig_fp,p->fp,512);
                p->sig_saved=*f;p->sig_oldmask=p->sig_mask;p->sig_active=1;
                p->sig_mask=filter_mask64(p->sig_mask|a.mask|SIGBIT64(n));
                if(a.flags&SA_RESETHAND64)memset(&p->actions[n],0,sizeof(a));
                f->rsp=sp;f->rip=a.handler;f->rdi=n;f->flags&=~UINT64_C(0x400);
                return 0;
            }
            n=SIGSEGV; /* invalid handler/stack terminates only this task */
        }
        p->term_signal=n;p->res.status=128+n;p->res.fault=UINT32_MAX;
        if(finish_task64(f))return 1;
        /* A new process is now current; inspect its pending signals. */
    }
}
