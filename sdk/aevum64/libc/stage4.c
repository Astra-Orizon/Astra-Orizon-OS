#include <aevum.h>
#include <aevum_stage4.h>
#include <fcntl.h>
#include <dirent.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>
#include <wctype.h>
#include <ctype.h>
static long cv4(long r){if(r<0){errno=-r;return -1;}return r;}
int fcntl(int fd,int cmd,...){
    int arg=0;
    if(cmd==F_DUPFD||cmd==F_DUPFD_CLOEXEC||cmd==F_SETFD||cmd==F_SETFL){
        va_list ap;va_start(ap,cmd);arg=va_arg(ap,int);va_end(ap);
    }
    return cv4(aevum_call(0xa01e,fd,cmd,arg));
}
struct aev_dir {char path[256];uint64_t cookie;int pending;aev_dir_wire next;struct dirent ent;};
DIR *opendir(const char *p){
    if(!p){errno=EFAULT;return NULL;}
    DIR *d=calloc(1,sizeof(*d));if(!d)return NULL;
    if(*p=='/'){if(strlen(p)>=sizeof(d->path))goto toolong;strcpy(d->path,p);}
    else{
        if(!getcwd(d->path,sizeof(d->path))){free(d);return NULL;}
        size_t n=strlen(d->path);
        if(n+strlen(p)+1>=sizeof(d->path))goto toolong;
        if(n>1)strcat(d->path,"/");
        if(!*p){free(d);errno=ENOENT;return NULL;}
        strcat(d->path,p);
    }
    long r=cv4(aevum_call(0xa01f,(uintptr_t)d->path,0,(uintptr_t)&d->next));
    if(r<0){free(d);return NULL;}d->pending=r?1:-1;return d;
toolong:free(d);errno=ENAMETOOLONG;return NULL;
}
struct dirent *readdir(DIR *d){
    if(!d){errno=EBADF;return NULL;}
    if(d->pending<0)return NULL;
    if(!d->pending){
        long r=cv4(aevum_call(0xa01f,(uintptr_t)d->path,d->cookie,(uintptr_t)&d->next));
        if(r<=0){if(!r)d->pending=-1;return NULL;}
    }
    d->pending=0;d->cookie=d->next.next;d->ent.d_ino=d->next.inode;
    d->ent.d_type=d->next.type;strcpy(d->ent.d_name,d->next.name);return &d->ent;
}
int closedir(DIR *d){if(!d){errno=EBADF;return -1;}free(d);return 0;}
void rewinddir(DIR *d){if(d){d->cookie=0;d->pending=0;}else errno=EBADF;}
int clock_gettime(clockid_t id,struct timespec *t){
    if(!t){errno=EFAULT;return -1;}aev_clock_wire w;
    if(cv4(aevum_call(0xa020,id,(uintptr_t)&w,0)))return -1;
    t->tv_sec=w.sec;t->tv_nsec=w.nsec;return 0;
}
time_t time(time_t *t){struct timespec s;if(clock_gettime(0,&s))return -1;if(t)*t=s.tv_sec;return s.tv_sec;}
int gettimeofday(struct timeval *t,void *tz){
    struct timespec s;if(clock_gettime(0,&s))return -1;
    if(t){t->tv_sec=s.tv_sec;t->tv_usec=s.tv_nsec/1000;}
    if(tz){struct timezone *z=tz;z->tz_minuteswest=z->tz_dsttime=0;}return 0;
}
clock_t times(struct tms *t){
    aev_times_wire w;long r=cv4(aevum_call(0xa021,(uintptr_t)&w,0,0));
    if(r>=0&&t){t->tms_utime=w.user;t->tms_stime=w.system;t->tms_cutime=w.child_user;t->tms_cstime=w.child_system;}return r;
}
clock_t clock(void){struct tms t;if(times(&t)<0)return -1;return t.tms_utime+t.tms_stime;}
double difftime(time_t a,time_t b){return (double)a-(double)b;}
static uint64_t ns4(const struct timespec *t){return (uint64_t)t->tv_sec*1000000000ull+t->tv_nsec;}
int nanosleep(const struct timespec *req,struct timespec *rem){
    if(!req||req->tv_sec<0||req->tv_nsec<0||req->tv_nsec>=1000000000L||
       (uint64_t)req->tv_sec>(UINT64_MAX-999999999)/1000000000ull){errno=EINVAL;return -1;}
    struct timespec now;if(clock_gettime(1,&now))return -1;
    uint64_t delta=ns4(req),start=ns4(&now);
    if(delta>UINT64_MAX-start){errno=EOVERFLOW;return -1;}
    uint64_t end=start+delta;
    long r=cv4(aevum_call(0xa023,end,0,0));
    if(r<0&&rem&&errno==EINTR){
        int e=errno;if(!clock_gettime(1,&now)){uint64_t left=ns4(&now)<end?end-ns4(&now):0;rem->tv_sec=left/1000000000ull;rem->tv_nsec=left%1000000000ull;}errno=e;
    }
    return r;
}
unsigned sleep(unsigned seconds){struct timespec t={seconds,0},rem=t;if(!nanosleep(&t,&rem))return 0;return (unsigned)rem.tv_sec+(rem.tv_nsec!=0);}
static int leap4(long y){return y%4==0&&(y%100!=0||y%400==0);}
static const int month4[]={31,28,31,30,31,30,31,31,30,31,30,31};
struct tm *gmtime_r(const time_t *v,struct tm *t){
    if(!v||!t){errno=EFAULT;return NULL;}
    /* Gregorian calendar, UTC, bounded to civil years 1..9999. */
    if(*v<-62135596800L||*v>253402300799L){errno=EOVERFLOW;return NULL;}
    long days=*v/86400,sec=*v%86400;if(sec<0){sec+=86400;days--;}
    long d=days,y=1970;
    while(d<0){y--;d+=365+leap4(y);}
    while(d>=365+leap4(y)){d-=365+leap4(y);y++;}
    int m=0;memset(t,0,sizeof(*t));t->tm_yday=d;
    while(d>=month4[m]+(m==1&&leap4(y))){d-=month4[m]+(m==1&&leap4(y));m++;}
    t->tm_year=y-1900;t->tm_mon=m;t->tm_mday=d+1;t->tm_hour=sec/3600;t->tm_min=sec/60%60;t->tm_sec=sec%60;
    t->tm_wday=(days+4)%7;if(t->tm_wday<0)t->tm_wday+=7;return t;
}
struct tm *localtime_r(const time_t *v,struct tm *t){return gmtime_r(v,t);}
struct tm *gmtime(const time_t *v){static struct tm t;return gmtime_r(v,&t);}
struct tm *localtime(const time_t *v){return gmtime(v);}
time_t mktime(struct tm *t){
    if(!t){errno=EFAULT;return -1;}
    long y=(long)t->tm_year+1900,m=t->tm_mon;y+=m/12;m%=12;if(m<0){m+=12;y--;}
    if(y<1||y>9999){errno=EOVERFLOW;return -1;}
    long d=0;if(y>=1970){for(long i=1970;i<y;i++)d+=365+leap4(i);}
    else for(long i=y;i<1970;i++)d-=365+leap4(i);
    for(int i=0;i<m;i++)d+=month4[i]+(i==1&&leap4(y));
    time_t v=(d+(long)t->tm_mday-1)*86400+(long)t->tm_hour*3600+(long)t->tm_min*60+t->tm_sec;
    return gmtime_r(&v,t)?v:-1;
}
static int deny4(void){errno=EROFS;return -1;}
int unlink(const char*p){(void)p;return deny4();}
int rmdir(const char*p){(void)p;return deny4();}
int link(const char*a,const char*b){(void)a;(void)b;return deny4();}
int rename(const char*a,const char*b){(void)a;(void)b;return deny4();}
int remove(const char*p){(void)p;return deny4();}
int mkdir(const char*p,mode_t m){(void)p;(void)m;return deny4();}
int chmod(const char*p,mode_t m){(void)p;(void)m;return deny4();}
int fchmod(int f,mode_t m){(void)m;struct stat s;if(fstat(f,&s))return -1;return deny4();}
int chown(const char*p,uid_t u,gid_t g){(void)p;(void)u;(void)g;return deny4();}
int mkstemp(char *p){(void)p;return deny4();}
char *mktemp(char *p){if(p)*p=0;errno=EROFS;return p;}
mode_t umask(mode_t m){return (mode_t)aevum_call(0xa022,m,0,0);}
int setuid(uid_t n){if(n==getuid())return 0;errno=EPERM;return -1;}
int seteuid(uid_t n){return setuid(n);}
int setgid(gid_t n){if(n==getgid())return 0;errno=EPERM;return -1;}
int setegid(gid_t n){return setgid(n);}
static struct passwd pw4={"root","*",0,0,"Aevum operator","/","/BASH.AEV"};
struct passwd *getpwuid(uid_t n){return n==0?&pw4:NULL;}
struct passwd *getpwnam(const char *p){return p&&!strcmp(p,"root")?&pw4:NULL;}
int gethostname(char*p,size_t n){if(!p){errno=EFAULT;return -1;}if(n<8){errno=ENAMETOOLONG;return -1;}memcpy(p,"AevumOS",8);return 0;}
char *ttyname(int fd){if(!isatty(fd))return NULL;errno=ENODEV;return NULL;} /* unnamed serial terminal */
long sysconf(int n){switch(n){case _SC_PAGESIZE:return 4096;case _SC_OPEN_MAX:return 64;case _SC_CLK_TCK:return 100;default:errno=EINVAL;return -1;}}
int ioctl(int fd,unsigned long req,...){(void)req;struct stat s;if(fstat(fd,&s))return -1;errno=isatty(fd)?ENOTSUP:ENOTTY;return -1;}
/* The terminal wire format has no speed field. Never report a fictitious baud rate. */
speed_t cfgetispeed(const struct termios *t){(void)t;errno=ENOTSUP;return (speed_t)-1;}
speed_t cfgetospeed(const struct termios *t){return cfgetispeed(t);}
int cfsetispeed(struct termios *t,speed_t s){(void)t;(void)s;errno=ENOTSUP;return -1;}
int cfsetospeed(struct termios *t,speed_t s){return cfsetispeed(t,s);}
static unsigned rng4=1;
void srand(unsigned s){rng4=s;}
int rand(void){rng4=rng4*1664525u+1013904223u;return (int)(rng4>>1);}
long random(void){return rand();}
void srandom(unsigned s){srand(s);}
double fabs(double x){return __builtin_fabs(x);}
double ldexp(double x,int e){
    if(!isfinite(x)||x==0)return x;
    if(e>2200)e=2200;if(e<-2200)e=-2200;
    while(e>0){x*=2;e--;if(!isfinite(x)){errno=ERANGE;break;}}
    while(e<0){x*=0.5;e++;if(x==0){errno=ERANGE;break;}}return x;
}
double frexp(double x,int *e){*e=0;if(!isfinite(x)||x==0)return x;while(fabs(x)>=1){x*=0.5;(*e)++;}while(fabs(x)<0.5){x*=2;(*e)--;}return x;}
size_t mbrtowc(wchar_t *w,const char *s,size_t n,mbstate_t *st){
    if(st)st->state=0;if(!s)return 0;if(!n)return (size_t)-2;
    unsigned c=(unsigned char)*s;if(c>127){errno=EILSEQ;return (size_t)-1;}if(w)*w=c;return c?1:0;
}
size_t mbrlen(const char*s,size_t n,mbstate_t*p){return mbrtowc(NULL,s,n,p);}
size_t wcrtomb(char*s,wchar_t w,mbstate_t*p){if(p)p->state=0;if(!s)return 1;if((unsigned)w>127){errno=EILSEQ;return (size_t)-1;}*s=w;return 1;}
int mbsinit(const mbstate_t*p){return !p||!p->state;}
wint_t btowc(int c){return c>=0&&c<128?(wint_t)c:WEOF;}
int wctob(wint_t c){return c<128?(int)c:EOF;}
size_t wcslen(const wchar_t*p){size_t n=0;while(p[n])n++;return n;}
wint_t towlower(wint_t c){return c<128?(wint_t)tolower(c):c;}
wint_t towupper(wint_t c){return c<128?(wint_t)toupper(c):c;}
int iswprint(wint_t c){return c>=32&&c<127;}
int iswalnum(wint_t c){return c<128&&isalnum(c);}
int iswalpha(wint_t c){return c<128&&isalpha(c);}
int iswspace(wint_t c){return c<128&&isspace(c);}
int iswupper(wint_t c){return c>='A'&&c<='Z';}
int iswlower(wint_t c){return c>='a'&&c<='z';}
