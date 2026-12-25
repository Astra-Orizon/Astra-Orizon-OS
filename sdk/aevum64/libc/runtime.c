#include <stdio.h>
#include <aevum.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <limits.h>
int errno;
char **environ;
long aevum_call(long n,uint64_t a,uint64_t b,uint64_t c)
{
    register long rax __asm__("rax")=n;
    __asm__ volatile("int $0xa0":"+a"(rax):"D"(a),"S"(b),"d"(c):"cc","memory");
    return rax;
}
static long call(long n,uint64_t a,uint64_t b,uint64_t c)
{
    long r=aevum_call(n,a,b,c);
    if(r<0){errno=(int)-r;return -1;}return r;
}
ssize_t read(int fd,void *p,size_t n){
    for(;;){
        long r=aevum_call(0xa001,fd,(uintptr_t)p,n);
        if(r==-EAGAIN&&isatty(fd)&&!(fcntl(fd,F_GETFL)&O_NONBLOCK)){aevum_yield();continue;}
        if(r<0){errno=(int)-r;return -1;}return r;
    }
}
ssize_t write(int fd,const void *p,size_t n){return call(0xa002,fd,(uintptr_t)p,n);}
int open(const char *p,int flags,...){return call(0xa003,(uintptr_t)p,flags,0);}
int close(int fd){return call(0xa004,fd,0,0);}
off_t lseek(int fd,off_t p,int w){return call(0xa005,fd,p,w);}
int dup(int fd){return call(0xa006,fd,0,0);}
int dup2(int a,int b){return call(0xa007,a,b,0);}
int pipe(int p[2]){return call(0xa008,(uintptr_t)p,0,0);}
pid_t getpid(void){return call(0xa009,0,0,0);}
int aevum_yield(void){return call(0xa00a,0,0,0);}
pid_t waitpid(pid_t p,int *s,int o){return call(0xa00b,p,(uintptr_t)s,o);}
pid_t wait(int *s){return waitpid(-1,s,0);}
pid_t fork(void){return call(0xa00c,0,0,0);}
int execve(const char *p,char *const a[],char *const e[]){return call(0xa00d,(uintptr_t)p,(uintptr_t)a,(uintptr_t)e);}
ssize_t aevum_console_read(void *p,size_t n){return call(0xa00e,(uintptr_t)p,n,0);}
void _exit(int s){aevum_call(0xa000,s,0,0);__asm__ volatile("ud2");__builtin_unreachable();}
void abort(void){__asm__ volatile("ud2");__builtin_unreachable();}
static void (*handlers[32])(void);static unsigned nh;
int atexit(void (*f)(void)){if(nh==32)return -1;handlers[nh++]=f;return 0;}
void exit(int s){while(nh)handlers[--nh]();fflush(NULL);_exit(s);}
extern int main(int,char **,char **);
void aevum_start(int argc,char **argv,char **envp){environ=envp;exit(main(argc,argv,envp));}

void *memset(void *p,int c,size_t n){unsigned char *d=p;while(n--)*d++=c;return p;}
void *memcpy(void *p,const void *q,size_t n){unsigned char *d=p;const unsigned char*s=q;while(n--)*d++=*s++;return p;}
void *memmove(void*p,const void*q,size_t n){unsigned char*d=p;const unsigned char*s=q;if((uintptr_t)d<(uintptr_t)s)return memcpy(p,q,n);while(n){n--;d[n]=s[n];}return p;}
int memcmp(const void*p,const void*q,size_t n){const unsigned char*a=p,*b=q;while(n--){if(*a!=*b)return *a-*b;a++;b++;}return 0;}
void *memchr(const void*p,int c,size_t n){const unsigned char*s=p;while(n--){if(*s==(unsigned char)c)return (void*)s;s++;}return NULL;}
size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;}
size_t strnlen(const char*s,size_t n){size_t i=0;while(i<n&&s[i])i++;return i;}
int strcmp(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return (unsigned char)*a-(unsigned char)*b;}
int strncmp(const char*a,const char*b,size_t n){while(n&&*a&&*a==*b){a++;b++;n--;}return n?(unsigned char)*a-(unsigned char)*b:0;}
char *strcpy(char*d,const char*s){memcpy(d,s,strlen(s)+1);return d;}
char *strncpy(char*d,const char*s,size_t n){size_t k=strnlen(s,n);memcpy(d,s,k);memset(d+k,0,n-k);return d;}
char *strcat(char*d,const char*s){strcpy(d+strlen(d),s);return d;}
char *strchr(const char*s,int c){for(;;s++){if(*s==(char)c)return (char*)s;if(!*s)return NULL;}}
char *strrchr(const char*s,int c){const char*r=NULL;do{if(*s==(char)c)r=s;}while(*s++);return (char*)r;}
char *strstr(const char*s,const char*p){size_t n=strlen(p);if(!n)return (char*)s;for(;*s;s++)if(!strncmp(s,p,n))return (char*)s;return NULL;}
char *strdup(const char*s){size_t n=strlen(s)+1;char*p=malloc(n);if(p)memcpy(p,s,n);return p;}
char *strerror(int e){switch(e){case 0:return "Success";case ENOENT:return "No such file";case EINVAL:return "Invalid argument";case ENOMEM:return "Out of memory";case EAGAIN:return "Try again";case EBADF:return "Bad descriptor";case ENOSYS:return "Not implemented";case EACCES:return "Permission denied";case EROFS:return "Read-only filesystem";case EPIPE:return "Broken pipe";default:return "AevumOS error";}}

char *getenv(const char *name){size_t n=strlen(name);if(environ)for(char **p=environ;*p;p++)if(!strncmp(*p,name,n)&&(*p)[n]=='=')return *p+n+1;return NULL;}
/* Own copied environment on first mutation. */
static char *env_owned[128];static int env_ready;
static int own_env(void){if(env_ready)return 0;unsigned i=0;if(environ)for(;environ[i];i++){if(i==127)goto fail;env_owned[i]=strdup(environ[i]);if(!env_owned[i])goto fail;}env_owned[i]=NULL;environ=env_owned;env_ready=1;return 0;
fail:while(i)free(env_owned[--i]);errno=ENOMEM;return -1;}
int setenv(const char*n,const char*v,int replace){if(!n||!*n||strchr(n,'=')||!v){errno=EINVAL;return -1;}if(own_env())return -1;size_t l=strlen(n);unsigned i=0;while(environ[i]&&(strncmp(environ[i],n,l)||environ[i][l]!='='))i++;if(environ[i]&&!replace)return 0;if(i==127){errno=ENOMEM;return -1;}size_t m=strlen(v);char*p=malloc(l+m+2);if(!p)return -1;memcpy(p,n,l);p[l]='=';memcpy(p+l+1,v,m+1);free(environ[i]);environ[i]=p;return 0;}
int unsetenv(const char*n){if(!n||!*n||strchr(n,'=')){errno=EINVAL;return -1;}if(own_env())return -1;size_t l=strlen(n);for(unsigned i=0;environ[i];i++)if(!strncmp(environ[i],n,l)&&environ[i][l]=='='){free(environ[i]);do{environ[i]=environ[i+1];}while(environ[i++]);break;}return 0;}
static unsigned long number(const char*s,char**end,int b,int *neg,int *overflow){const char*orig=s;while(isspace(*s))s++;*neg=*s=='-';if(*s=='-'||*s=='+')s++;if(b!=0&&(b<2||b>36)){errno=EINVAL;if(end)*end=(char*)orig;return 0;}
if((b==0||b==16)&&s[0]=='0'&&(s[1]=='x'||s[1]=='X')&&isxdigit(s[2])){b=16;s+=2;}if(!b)b=*s=='0'?8:10;const char*start=s;unsigned long v=0;for(;;s++){int d=isdigit(*s)?*s-'0':isalpha(*s)?tolower(*s)-'a'+10:99;if(d>=b)break;if(v>(ULONG_MAX-d)/(unsigned)b)*overflow=1;else if(!*overflow)v=v*b+d;}if(end)*end=(char*)(s==start?orig:s);return v;}
unsigned long strtoul(const char*s,char**e,int b){int neg=0,ov=0;unsigned long v=number(s,e,b,&neg,&ov);if(ov){errno=ERANGE;return ULONG_MAX;}return neg?0-v:v;}
long strtol(const char*s,char**e,int b){int neg=0,ov=0;unsigned long v=number(s,e,b,&neg,&ov);if(ov||v>(unsigned long)LONG_MAX+(unsigned)neg){errno=ERANGE;return neg?LONG_MIN:LONG_MAX;}return neg?(long)(0-v):(long)v;}
int atoi(const char*s){return (int)strtol(s,NULL,10);}
