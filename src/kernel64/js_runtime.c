#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <sys/time.h>

extern void js_console64(const char *);
extern int js_clock64(long *);
extern int vsnprintf_(char *, size_t, const char *, va_list);
extern int __secs_to_tm(long long, struct tm *);

void putchar_(char c){
    char s[2]={c,0};
    js_console64(s);
}

int vsnprintf(char *s,size_t n,const char *fmt,va_list ap){
    return vsnprintf_(s,n,fmt,ap);
}

int snprintf(char *s,size_t n,const char *fmt,...){
    va_list ap;
    va_start(ap,fmt);
    int r=vsnprintf_(s,n,fmt,ap);
    va_end(ap);
    return r;
}

int fprintf(FILE *stream,const char *fmt,...){
    (void)stream;
    char buf[2048];
    va_list ap;
    va_start(ap,fmt);
    int r=vsnprintf_(buf,sizeof(buf),fmt,ap);
    va_end(ap);
    js_console64(buf);
    return r;
}

int gettimeofday(struct timeval *tv,void *tz){
    (void)tz;
    long seconds;
    if(!js_clock64(&seconds))return -1;
    tv->tv_sec=seconds;
    tv->tv_usec=0;
    return 0;
}

struct tm *localtime_r(const time_t *t,struct tm *out){
    if(__secs_to_tm(*t,out)<0)return 0;
    out->tm_isdst=0;
    out->tm_gmtoff=0;
    out->tm_zone="UTC";
    return out;
}

__attribute__((noreturn))
void abort(void){
    js_console64("[FAIL] Native JavaScript runtime aborted\n");
    for(;;)__asm__ volatile("cli; hlt");
}

__attribute__((noreturn))
void __assert_fail(const char *expr,const char *file,
                   unsigned int line,const char *func){
    char buf[512];
    snprintf(buf,sizeof(buf),
        "Assertion failed: %s (%s:%u, %s)\n",
        expr,file,line,func);
    js_console64(buf);
    abort();
}
