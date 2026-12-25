#include "aevum_ioabi.h"
#define TTY_ORNL 1u
#define TTY_ECHO 1u
#define TTY_CANON 2u
#define TTY_ISIG 4u
#define TTY_ECHOE 8u
#define TTY_ECHONL 16u
#define TTY_ECHOK 32u
static aev_tty_wire tty64;
static unsigned char tty_line64[1024];
static unsigned tty_len64,tty_pos64;
static int tty_ready64,tty_eof64;
extern long stdio_write64(int,const void *,size_t);
extern int stdio_flush64(int);
static void tty_reset64(void)
{
    memset(&tty64,0,sizeof(tty64));
    tty64.iflag=TTY_ORNL;tty64.cflag=7;
    tty64.lflag=TTY_ECHO|TTY_CANON|TTY_ISIG|TTY_ECHOE;
    tty64.cc[0]=3;tty64.cc[1]=127;tty64.cc[2]=21;tty64.cc[3]=4;tty64.cc[4]=1;
    tty_len64=tty_pos64=0;tty_ready64=tty_eof64=0;
}
static int tty_byte64(void)
{
    if(input64)return input64();
    unsigned char st;
    __asm__ volatile("inb %1,%0":"=a"(st):"Nd"((uint16_t)0x3fd));
    if(!(st&1))return -1;
    __asm__ volatile("inb %1,%0":"=a"(st):"Nd"((uint16_t)0x3f8));
    return st;
}
static long tty_read64(uint64_t va,size_t n)
{
    if(!n)return 0;
    if(n>65536)return -E2BIG;
    if(user_range64(&space,va,n,1))return -EFAULT;
    if(tty_ready64){
        unsigned k=tty_len64-tty_pos64;
        if(k>n)k=(unsigned)n;
        if(k&&user_copy64(&space,va,tty_line64+tty_pos64,k,1))return -EFAULT;
        tty_pos64+=k;
        if(tty_pos64==tty_len64){tty_len64=tty_pos64=0;tty_ready64=0;}
        return k;
    }
    if(tty_eof64){tty_eof64=0;return 0;}
    user_task64 *task=&tasks64[current64];
    if(task->sig_pending&~task->sig_mask)return -EINTR;
    int c=tty_byte64();if(c<0)return -EAGAIN;
    unsigned char ch=(unsigned char)c;
    if(ch=='\r'&&(tty64.iflag&256u))return -EAGAIN;
    if(ch=='\r'&&(tty64.iflag&TTY_ORNL))ch='\n';
    else if(ch=='\n'&&(tty64.iflag&128u))ch='\r';
    if((tty64.lflag&TTY_ISIG)&&tty64.cc[0]&&ch==tty64.cc[0]){
        tty_len64=tty_pos64=0;queue_signal64(&tasks64[current64],SIGINT);
        return -EINTR;
    }
    if(!(tty64.lflag&TTY_CANON)){
        if(tty64.lflag&TTY_ECHO)stdio_write64(1,&ch,1);
        return user_copy64(&space,va,&ch,1,1)?-EFAULT:1;
    }
    if(ch==tty64.cc[1]||ch==8){
        if(tty_len64){tty_len64--;if(tty64.lflag&TTY_ECHOE)stdio_write64(1,"\b \b",3);}
        return -EAGAIN;
    }
    if(tty64.cc[2]&&ch==tty64.cc[2]){tty_len64=0;if((tty64.lflag&(TTY_ECHO|TTY_ECHOK))==(TTY_ECHO|TTY_ECHOK))stdio_write64(1,"\n",1);return -EAGAIN;}
    if(tty64.cc[3]&&ch==tty64.cc[3]){
        if(!tty_len64)return 0;
        tty_ready64=1;return tty_read64(va,n);
    }
    if(tty_len64==sizeof(tty_line64)-1&&ch!='\n')return -EAGAIN;
    tty_line64[tty_len64++]=ch;
    if((tty64.lflag&TTY_ECHO)||(ch=='\n'&&(tty64.lflag&TTY_ECHONL)))stdio_write64(1,&ch,1);
    if(ch=='\n'){tty_ready64=1;return tty_read64(va,n);}
    return -EAGAIN;
}
static int tty_discard64(void)
{
    if(input64){
        if(!stage9_flush64)return -ENOTSUP;
        stage9_flush64();
        tty_len64=tty_pos64=0;tty_ready64=tty_eof64=0;
        return 0;
    }
    for(unsigned i=0;i<4096;i++)if(tty_byte64()<0){
        tty_len64=tty_pos64=0;tty_ready64=tty_eof64=0;return 0;
    }
    return -EAGAIN;
}
static long tty_ioctl64(user_frame64 *f,int op)
{
    aev_stat_wire st;
    if(vfs_fstat64((int)f->rdi,&st)<0)return -EBADF;
    if(vfs_terminal_id64((int)f->rdi)<0)return -ENOTTY;
    if(op==0)return user_copy64(&space,f->rsi,&tty64,sizeof(tty64),1);
    if(op==2){
        if(f->rsi>2)return -EINVAL;
        if(f->rsi!=0&&stdio_flush64(1)<0)return -EIO;
        if(f->rsi!=1)return tty_discard64();
        return 0;
    }
    if(f->rsi>2)return -EINVAL;
    aev_tty_wire next;
    if(user_copy64(&space,f->rdx,&next,sizeof(next),0))return -EFAULT;
    if((next.iflag&~(TTY_ORNL|128u|256u))||next.oflag||next.cflag!=7||
       (next.lflag&~63u)||next.cc[4]!=1||next.cc[5])return -ENOTSUP;
    if(f->rsi!=0&&stdio_flush64(1)<0)return -EIO;
    if(f->rsi==2){int rc=tty_discard64();if(rc)return rc;}
    if(f->rsi==2||((next.lflag^tty64.lflag)&TTY_CANON)){
        tty_len64=tty_pos64=0;tty_ready64=tty_eof64=0;
    }
    tty64=next;
    return 0;
}

/* Normalize FAT paths in the native single-volume namespace. */
static int path64(const char *cwd,const char *in,char out[256])
{
    if(!*in)return -ENOENT;
    size_t n=1;out[0]='/';out[1]=0;
    if(*in!='/'){n=strlen(cwd);memcpy(out,cwd,n+1);}
    while(*in){
        while(*in=='/')in++;
        if(!*in)break;
        const char *start=in;
        while(*in&&*in!='/')in++;
        size_t k=in-start;
        if(k==1&&start[0]=='.')continue;
        if(k==2&&start[0]=='.'&&start[1]=='.'){
            while(n>1&&out[n-1]!='/')n--;
            if(n>1)n--;
            out[n]=0;continue;
        }
        if(k>12||n+(n>1)+k>=256)return -ENAMETOOLONG;
        if(n>1)out[n++]='/';
        memcpy(out+n,start,k);n+=k;out[n]=0;
    }
    return 0;
}
static int task_path64(uint64_t va,char out[256])
{
    char in[256];int rc=user_string64(va,in,sizeof(in));
    if(rc)return rc;
    return path64(tasks64[current64].cwd,in,out);
}
static int namespace_stat64(const char *path,aev_stat_wire *st)
{
    if(!strcmp(path,"/")){memset(st,0,sizeof(*st));st->mode=AEV_DIR|0555;st->nlink=1;st->inode=1;return 0;}
    return aevum_file_stat64(path,st);
}
static long stat_task64(user_frame64 *f,int fd)
{
    aev_stat_wire st;int rc;
    if(fd){rc=vfs_fstat64((int)f->rdi,&st);if(rc<0)return -errno;}
    else {char path[256];rc=task_path64(f->rdi,path);if(rc)return rc;rc=namespace_stat64(path,&st);if(rc)return rc;}
    return user_copy64(&space,f->rsi,&st,sizeof(st),1);
}
static long cwd_task64(user_frame64 *f,int change)
{
    user_task64 *p=&tasks64[current64];
    if(!change){
        size_t n=strlen(p->cwd)+1;
        if(f->rsi<n)return -ERANGE;
        return user_copy64(&space,f->rdi,p->cwd,n,1);
    }
    char path[256];int rc=task_path64(f->rdi,path);aev_stat_wire st;
    if(rc)return rc;
    rc=namespace_stat64(path,&st);if(rc)return rc;
    if((st.mode&0170000)!=AEV_DIR)return -ENOTDIR;
    memcpy(p->cwd,path,strlen(path)+1);
    return 0;
}

/* Alarm clock: TSC frequency from CPUID or bounded PIT calibration.
 * Signals are delivered at cooperative kernel boundaries, not IRQs. */
static uint64_t timer_hz64;
static uint64_t timer_ticks64(void)
{
    unsigned a,d;__asm__ volatile("lfence; rdtsc":"=a"(a),"=d"(d));return ((uint64_t)d<<32)|a;
}
static unsigned char timer_in64(uint16_t p){unsigned char v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
static void timer_out64(uint16_t p,unsigned char v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static uint64_t timer_frequency64(void)
{
    if(timer_hz64)return timer_hz64;
    unsigned a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0),"c"(0));
    if(a>=0x15){
        __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0x15),"c"(0));
        if(a&&b&&c){timer_hz64=(uint64_t)c*b/a;return timer_hz64;}
    }
    unsigned char old=timer_in64(0x61);
    timer_out64(0x61,old&~3u);
    timer_out64(0x43,0xb0);
    unsigned count=11932;
    timer_out64(0x42,(unsigned char)count);timer_out64(0x42,(unsigned char)(count>>8));
    uint64_t start=timer_ticks64();
    timer_out64(0x61,(old&~2u)|1u);
    unsigned loops=0;while(!(timer_in64(0x61)&0x20)&&++loops<1000000u){}
    uint64_t end=timer_ticks64();timer_out64(0x61,old);
    if(loops>=1000000u||end<=start)return 0;
    timer_hz64=(end-start)*100;return timer_hz64;
}
static void alarm_poll64(void)
{
    if(!timer_hz64)return;
    uint64_t now=timer_ticks64();
    for(unsigned i=0;i<USER_TASKS64;i++){
        user_task64 *p=&tasks64[i];
        if(p->state!=UFREE&&p->state!=UZOMBIE&&p->alarm_ticks&&now>=p->alarm_ticks){
            p->alarm_ticks=0;queue_signal64(p,SIGALRM);
        }
    }
}
static long alarm_task64(user_frame64 *f)
{
    if(f->rdi>UINT32_MAX)return -EINVAL;
    uint64_t hz=timer_frequency64();if(!hz)return -ENOTSUP;
    user_task64 *p=&tasks64[current64];
    uint64_t now=timer_ticks64(),old=p->alarm_ticks;
    if(f->rdi&&f->rdi>(UINT64_MAX-now)/hz)return -EOVERFLOW;
    p->alarm_ticks=f->rdi?now+f->rdi*hz:0;
    return old>now?(long)((old-now-1)/hz+1):0;
}
