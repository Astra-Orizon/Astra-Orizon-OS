#include "aevum_stage4.h"
static uint64_t epoch_ticks64,entry_ticks64;
static int rtc_leap64(unsigned y){return y%4==0&&(y%100!=0||y%400==0);}
static unsigned char cmos64(unsigned char reg)
{
    timer_out64(0x70,0x80|reg);
    return timer_in64(0x71);
}
static int rtc_sample64(unsigned char a[8])
{
    unsigned i=0;
    while((cmos64(10)&128)&&++i<100000){}
    if(i>=100000){timer_out64(0x70,0);return 0;}
    const unsigned char regs[]={0,2,4,7,8,9,0x32,11};
    for(i=0;i<8;i++)a[i]=cmos64(regs[i]);
    int valid=!(cmos64(10)&128);
    timer_out64(0x70,0);
    return valid;
}
static int rtc_epoch64(int64_t *out)
{
    unsigned char a[8],b[8];int stable=0;
    for(int i=0;i<12;i++)if(rtc_sample64(a)&&rtc_sample64(b)&&!memcmp(a,b,8)){stable=1;break;}
    if(!stable)return -EIO;
    unsigned pm=a[2]&128;a[2]&=127;
    if(!(a[7]&4))for(int i=0;i<7;i++){
        if(i==6&&(a[i]==0xff||!a[i])){a[i]=0;continue;}
        if((a[i]&15)>9||(a[i]>>4)>9)return -EIO;
        a[i]=(a[i]>>4)*10+(a[i]&15);
    }
    if(!(a[7]&2)){if(a[2]<1||a[2]>12)return -EIO;a[2]=(a[2]%12)+(pm?12:0);}
    unsigned y=(a[6]>=19&&a[6]<=99)?100*a[6]+a[5]:(a[5]>=70?1900+a[5]:2000+a[5]);
    static const unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned m=a[4],d=a[3];
    if(y<1970||m<1||m>12||!d||d>md[m-1]+(m==2&&rtc_leap64(y))||a[0]>59||a[1]>59||a[2]>23)return -EIO;
    int64_t days=0;
    for(unsigned n=1970;n<y;n++)days+=365+rtc_leap64(n);
    for(unsigned n=1;n<m;n++)days+=md[n-1]+(n==2&&rtc_leap64(y));
    *out=(days+d-1)*86400+a[2]*3600+a[1]*60+a[0];return 0;
}
static long clock_task64(user_frame64 *f)
{
    aev_clock_wire w={0};int rc=0;
    if(f->rdi==0)rc=rtc_epoch64(&w.sec);
    else if(f->rdi==1){
        uint64_t hz=timer_frequency64();if(!hz)return -ENOTSUP;
        uint64_t t=timer_ticks64()-epoch_ticks64;
        w.sec=t/hz;w.nsec=(t%hz)*1000000000ull/hz;
    }else return -EINVAL;
    return rc?rc:user_copy64(&space,f->rsi,&w,sizeof(w),1);
}
static int64_t ticks_to_clock64(uint64_t t)
{
    return (t/timer_hz64)*100+(t%timer_hz64)*100/timer_hz64;
}
static long times_task64(user_frame64 *f)
{
    if(!timer_hz64)return -ENOTSUP;
    user_task64 *p=&tasks64[current64];
    aev_times_wire w={ticks_to_clock64(p->user_ticks),ticks_to_clock64(p->sys_ticks),
                       ticks_to_clock64(p->child_user),ticks_to_clock64(p->child_sys)};
    if(f->rdi&&user_copy64(&space,f->rdi,&w,sizeof(w),1))return -EFAULT;
    return ticks_to_clock64(timer_ticks64()-epoch_ticks64);
}
extern int aevum_file_dirnext64(const char *,uint64_t,aev_dir_wire *);
static long dir_task64(user_frame64 *f)
{
    char path[256];aev_dir_wire w;
    int rc=task_path64(f->rdi,path);if(rc)return rc;
    rc=aevum_file_dirnext64(path,f->rsi,&w);
    if(rc<=0)return rc;
    return user_copy64(&space,f->rdx,&w,sizeof(w),1)?-EFAULT:1;
}
/* Absolute monotonic nanosecond deadline. Retry cooperatively, including
 * when other tasks are ready; pending caught signals interrupt the wait. */
static long sleep_task64(user_frame64 *f,int *switched)
{
    if(!timer_hz64)return -ENOTSUP;
    for(;;){
        alarm_poll64();
        user_task64 *p=&tasks64[current64];
        if(p->sig_pending&~p->sig_mask)return -EINTR;
        uint64_t t=timer_ticks64()-epoch_ticks64;
        uint64_t now=(t/timer_hz64)*1000000000ull+(t%timer_hz64)*1000000000ull/timer_hz64;
        if(now>=f->rdi)return 0;
        if(retry_task64(f,0)){*switched=1;return 0;}
        __asm__ volatile("pause");
    }
}
