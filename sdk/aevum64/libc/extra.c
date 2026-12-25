#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
/* In-place heapsort: no recursion or extra allocation. */
static void swap(unsigned char *a,unsigned char *b,size_t z)
{while(z--){unsigned char c=*a;*a++=*b;*b++=c;}}
static void sift(unsigned char *p,size_t n,size_t root,size_t z,int(*cmp)(const void*,const void*))
{
    while(root<n/2){
        size_t child=root*2+1;
        if(child+1<n&&cmp(p+child*z,p+(child+1)*z)<0)child++;
        if(cmp(p+root*z,p+child*z)>=0)break;
        swap(p+root*z,p+child*z,z);root=child;
    }
}
void qsort(void *base,size_t n,size_t z,int(*cmp)(const void*,const void*))
{
    if(n<2||!z||n>SIZE_MAX/z)return;
    unsigned char*p=base;
    for(size_t i=n/2;i;i--)sift(p,n,i-1,z,cmp);
    for(size_t i=n-1;i;i--){swap(p,p+i*z,z);sift(p,i,0,z,cmp);}
}
void *bsearch(const void *key,const void *base,size_t n,size_t z,int(*cmp)(const void*,const void*))
{
    if(!z||n>SIZE_MAX/z)return NULL;
    const unsigned char*p=base;size_t lo=0,hi=n;
    while(lo<hi){size_t m=lo+(hi-lo)/2;int c=cmp(key,p+m*z);if(c<0)hi=m;else if(c>0)lo=m+1;else return (void*)(p+m*z);}
    return NULL;
}
size_t strspn(const char*s,const char*a){size_t n=0;while(s[n]&&strchr(a,s[n]))n++;return n;}
size_t strcspn(const char*s,const char*a){size_t n=0;while(s[n]&&!strchr(a,s[n]))n++;return n;}
char *strpbrk(const char*s,const char*a){s+=strcspn(s,a);return *s?(char*)s:NULL;}
char *strncat(char*d,const char*s,size_t n){size_t l=strlen(d),k=strnlen(s,n);memcpy(d+l,s,k);d[l+k]=0;return d;}
char *strndup(const char*s,size_t n){size_t k=strnlen(s,n);if(k==SIZE_MAX)return NULL;char*p=malloc(k+1);if(p){memcpy(p,s,k);p[k]=0;}return p;}
char *strtok_r(char*s,const char*d,char**save){if(!s)s=*save;if(!s)return NULL;s+=strspn(s,d);if(!*s){*save=NULL;return NULL;}char*end=s+strcspn(s,d);if(*end){*end=0;*save=end+1;}else *save=NULL;return s;}
char *strtok(char*s,const char*d){static char*save;return strtok_r(s,d,&save);}
int strcasecmp(const char*a,const char*b){while(*a&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}return tolower((unsigned char)*a)-tolower((unsigned char)*b);}
int strncasecmp(const char*a,const char*b,size_t n){while(n&&*a&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;n--;}return n?tolower((unsigned char)*a)-tolower((unsigned char)*b):0;}
int ffs(int v){if(!v)return 0;unsigned u=v;int n=1;while(!(u&1)){u>>=1;n++;}return n;}
#include <locale.h>
#include <limits.h>
#include <unistd.h>
int abs(int x){return x<0?-x:x;}
long labs(long x){return x<0?-x:x;}
long long llabs(long long x){return x<0?-x:x;}
/* Aevum64 LP64: long and long long have exactly the same range. */
_Static_assert(sizeof(long)==sizeof(long long),"LP64 required");
long long strtoll(const char*s,char**e,int b){return strtol(s,e,b);}
unsigned long long strtoull(const char*s,char**e,int b){return strtoul(s,e,b);}
long atol(const char*s){return strtol(s,NULL,10);}
long long atoll(const char*s){return strtoll(s,NULL,10);}
int execv(const char*p,char*const a[]){return execve(p,a,environ);}
int strcoll(const char*a,const char*b){return strcmp(a,b);}
size_t strxfrm(char*d,const char*s,size_t n){size_t k=strlen(s);if(n){size_t count=k<n?k+1:n;memcpy(d,s,count);}return k;}
char *setlocale(int c,const char*s){
    if(c<LC_ALL||c>LC_MESSAGES)return NULL;
    if(!s)return "C";
    if(!*s){
        static const char *names[]={NULL,"LC_COLLATE","LC_CTYPE","LC_MONETARY","LC_NUMERIC","LC_TIME","LC_MESSAGES"};
        const char *all=getenv("LC_ALL");
        if(all&&*all)s=all;
        else {
            for(int i=1;i<=6;i++){
                if(c!=LC_ALL&&c!=i)continue;
                const char *v=getenv(names[i]);
                if(!v||!*v)v=getenv("LANG");
                if(v&&*v&&strcmp(v,"C")&&strcmp(v,"POSIX"))return NULL;
            }
            return "C";
        }
    }
    if(!strcmp(s,"C")||!strcmp(s,"POSIX"))return "C";
    return NULL;
}
struct lconv *localeconv(void){
    static struct lconv lc={
        ".", "", "", "", "", "", "", "", "", "",
        CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,
        CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX,CHAR_MAX
    };
    return &lc;
}
