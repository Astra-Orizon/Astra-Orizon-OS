#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/stat.h>
#include <termios.h>
#include <pwd.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <setjmp.h>
#define CHECK(x) do{if(!(x)){printf("[FAIL] Stage4 line %d errno %d\n",__LINE__,errno);return 1;}}while(0)
static volatile sig_atomic_t fired;
static void onalarm(int s){if(s==SIGALRM)fired=1;}
static uint64_t fp_yield(uint64_t v){
    uint64_t r;
    __asm__ volatile("movq %1,%%xmm15; mov $0xa00a,%%eax; int $0xa0; movq %%xmm15,%0":"=r"(r):"r"(v):"rax","xmm15","memory","cc");
    return r;
}
int main(int argc,char **argv){
    if(argc>1){
        CHECK(!strcmp(argv[1],"execcheck"));
        CHECK(fcntl(10,F_GETFD)==-1&&errno==EBADF);
        CHECK(fcntl(11,F_GETFD)==0);
        CHECK(write(11,"x",1)==1);return 0;
    }
    int p[2],st;char b;
    CHECK(pipe(p)==0);
    CHECK(fcntl(p[1],F_DUPFD_CLOEXEC,10)==10);
    CHECK(fcntl(p[1],F_DUPFD,11)==11);
    CHECK(fcntl(10,F_GETFD)==FD_CLOEXEC&&fcntl(11,F_GETFD)==0);
    CHECK(fcntl(p[0],F_SETFL,O_NONBLOCK)==0);
    int duplicate=dup(p[0]);CHECK(duplicate>=0&&(fcntl(duplicate,F_GETFL)&O_NONBLOCK));
    CHECK(read(p[0],&b,1)==-1&&errno==EAGAIN);
    CHECK(close(duplicate)==0);
    CHECK(execve("/MISSING.AEV",argv,environ)==-1&&fcntl(10,F_GETFD)==FD_CLOEXEC);
    int child=fork();CHECK(child>=0);
    if(!child){
        CHECK(fp_yield(0x123456789abcdef0ull)==0x123456789abcdef0ull);
        char *a[]={"STAGE4.AEV","execcheck",NULL};execve("/STAGE4.AEV",a,environ);return 2;
    }
    CHECK(fp_yield(0xfedcba9876543210ull)==0xfedcba9876543210ull);
    CHECK(waitpid(child,&st,0)==child&&WIFEXITED(st)&&!WEXITSTATUS(st));
    CHECK(read(p[0],&b,1)==1&&b=='x');
    CHECK(close(10)==0&&close(11)==0&&close(p[0])==0&&close(p[1])==0);
    static jmp_buf jb;
    unsigned orig_mxcsr,changed,actual;
    __asm__ volatile("stmxcsr %0":"=m"(orig_mxcsr));
    if(!setjmp(jb)){
        changed=(orig_mxcsr&~0x6000u)|0x4000u;
        __asm__ volatile("ldmxcsr %0"::"m"(changed));
        longjmp(jb,1);
    }
    __asm__ volatile("stmxcsr %0":"=m"(actual));CHECK(actual==orig_mxcsr);
    volatile double f=1.25,g=2.5;CHECK(f*g==3.125);
    int exp=0;CHECK(frexp(8.0,&exp)==0.5&&exp==4&&ldexp(0.5,4)==8.0);
    struct timespec start,end,req={0,20000000};
    CHECK(clock_gettime(CLOCK_MONOTONIC,&start)==0&&nanosleep(&req,NULL)==0&&clock_gettime(CLOCK_MONOTONIC,&end)==0);
    CHECK((end.tv_sec-start.tv_sec)*1000000000L+end.tv_nsec-start.tv_nsec>=20000000);
    time_t now=time(NULL);CHECK(now>=1577836800L&&now<=4102444800L);
    struct tm *t=gmtime(&now);CHECK(t&&mktime(t)==now);
    struct tms tm;CHECK(times(&tm)>=0&&tm.tms_utime>=0);
    CHECK(signal(SIGALRM,onalarm)!=SIG_ERR);alarm(1);CHECK(sleep(3)>0&&fired);
    CHECK(getpwuid(getuid())&&getpwnam("root")&&setuid(0)==0&&setuid(9)==-1&&errno==EPERM);
    CHECK(umask(077)==022&&umask(022)==077);
    CHECK(unlink("/TEST.TXT")==-1&&errno==EROFS);
    CHECK(mkdir("/NO",0777)==-1&&errno==EROFS);
    struct termios tty;CHECK(tcgetattr(0,&tty)==0);
    struct termios old=tty;tty.c_iflag|=IGNCR;tty.c_lflag|=ECHOK;
    CHECK(tcsetattr(0,TCSANOW,&tty)==0&&tcgetattr(0,&tty)==0&&(tty.c_iflag&IGNCR));
    CHECK(tcsetattr(0,TCSANOW,&old)==0);
    puts("[PASS] Native fcntl, CLOEXEC, FP context, RTC, sleep, CPU accounting, identity, read-only mutations and TTY");
    return 0;
}
