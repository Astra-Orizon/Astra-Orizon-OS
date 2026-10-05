#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
extern unsigned int astra_js_clock_seconds(void);
int gettimeofday(struct timeval*t,void*zone){(void)zone;t->tv_sec=(long)astra_js_clock_seconds();t->tv_usec=0;return 0;}
/* The guest clock and JavaScript local timezone are UTC. QuickJS only reads
 * tm_gmtoff from this private adapter; this is not a general libc export. */
struct tm *localtime_r(const time_t*t,struct tm*out){(void)t;memset(out,0,sizeof(*out));out->tm_zone="UTC";return out;}
void *memchr(const void*p,int c,size_t n){const unsigned char*s=p;while(n--){if(*s==(unsigned char)c)return(void*)s;s++;}return 0;}
char *strrchr(const char*s,int c){const char*r=0;do{if(*s==(char)c)r=s;}while(*s++);return(char*)r;}
int strncmp(const char*a,const char*b,size_t n){while(n&&*a&&*a==*b){a++;b++;n--;}return n?(unsigned char)*a-(unsigned char)*b:0;}
/* The engine uses this for diagnostic dumps only. Runtime errors are
 * delivered to the browser through astra_js_error instead. */
int fprintf(FILE*f,const char*format,...){(void)f;char text[256];va_list a;va_start(a,format);int n=vsnprintf(text,sizeof(text),format,a);va_end(a);return n;}
