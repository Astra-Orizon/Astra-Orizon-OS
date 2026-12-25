#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
struct AEV_FILE {int fd,err,eof,push,owned;int mode,ownbuf;char *buf;size_t cap,used;FILE *next;};
static FILE *streams;
static FILE in={.fd=0,.push=-1},out={.fd=1,.push=-1},error={.fd=2,.push=-1};
FILE *stdin=&in,*stdout=&out,*stderr=&error;
FILE *fdopen(int fd,const char *mode){if(!mode||(*mode!='r'&&*mode!='w'&&*mode!='a')){errno=EINVAL;return NULL;}FILE*f=malloc(sizeof(*f));if(f){*f=(FILE){.fd=fd,.push=-1,.owned=1};f->next=streams;streams=f;}return f;}
FILE *fopen(const char *p,const char *mode){if(!mode||(strcmp(mode,"r")&&strcmp(mode,"rb"))){errno=EROFS;return NULL;}int fd=open(p,O_RDONLY);if(fd<0)return NULL;FILE*f=fdopen(fd,mode);if(!f)close(fd);return f;}
int fclose(FILE*f){
    if(!f){errno=EINVAL;return EOF;}int r=fflush(f);if(close(f->fd)<0)r=EOF;
    if(f->ownbuf)free(f->buf);
    f->buf=NULL;f->used=f->cap=0;
    if(f->owned){FILE **p=&streams;while(*p&&*p!=f)p=&(*p)->next;if(*p)*p=f->next;free(f);}
    return r;
}
int fflush(FILE*f){
    if(!f){int r=0;if(fflush(stdout)<0)r=EOF;if(fflush(stderr)<0)r=EOF;
        for(FILE *p=streams;p;p=p->next)if(fflush(p)<0)r=EOF;
        return r;}
    size_t done=0;
    while(done<f->used){ssize_t n=write(f->fd,f->buf+done,f->used-done);
        if(n<=0){if(done)memmove(f->buf,f->buf+done,f->used-done);f->used-=done;f->err=1;return EOF;}
        done+=(size_t)n;}
    f->used=0;return 0;
}
int setvbuf(FILE*f,char*b,int mode,size_t size){
    if(!f||mode<0||mode>2){errno=EINVAL;return -1;}
    if(fflush(f)<0)return -1;
    int owned=0;
    if(mode!=_IONBF){if(!size)size=BUFSIZ;if(!b){b=malloc(size);if(!b)return -1;owned=1;}}
    else{b=NULL;size=0;}
    if(f->ownbuf)free(f->buf);
    f->buf=b;f->cap=size;f->used=0;f->mode=mode;f->ownbuf=owned;return 0;
}
void setlinebuf(FILE*f){(void)setvbuf(f,NULL,_IOLBF,BUFSIZ);}

int fileno(FILE*f){return f->fd;}
int feof(FILE*f){return f->eof;}
int ferror(FILE*f){return f->err;}
void clearerr(FILE*f){f->err=f->eof=0;}
size_t fread(void*p,size_t sz,size_t n,FILE*f){
 if(!sz||!n)return 0;
 if(n>SIZE_MAX/sz){errno=EOVERFLOW;f->err=1;return 0;}
 if(fflush(f)<0)return 0;
 size_t total=sz*n,d=0;unsigned char*b=p;if(f->push>=0){b[d++]=f->push;f->push=-1;}
 while(d<total){size_t k=total-d;if(k>65536)k=65536;ssize_t r=read(f->fd,b+d,k);if(r<0){f->err=1;break;}if(!r){f->eof=1;break;}d+=(size_t)r;if((size_t)r<k)break;}return d/sz;
}
size_t fwrite(const void*p,size_t sz,size_t n,FILE*f){
 if(!sz||!n)return 0;
 if(n>SIZE_MAX/sz){errno=EOVERFLOW;f->err=1;return 0;}
 size_t total=sz*n,d=0;const unsigned char*b=p;
 if(f->buf&&f->cap){
    if(f->used==f->cap&&fflush(f)<0)return 0;
    while(d<total){f->buf[f->used++]=(char)b[d++];
      if(f->used==f->cap||(f->mode==_IOLBF&&b[d-1]=='\n'))if(fflush(f)<0)break;}
    return d/sz;
 }
 while(d<total){size_t k=total-d;if(k>65536)k=65536;ssize_t r=write(f->fd,b+d,k);if(r<=0){f->err=1;break;}d+=(size_t)r;}return d/sz;
}
int fgetc(FILE*f){unsigned char c;return fread(&c,1,1,f)==1?c:EOF;}
int getc(FILE*f){return fgetc(f);}int getchar(void){return fgetc(stdin);}
int ungetc(int c,FILE*f){if(c==EOF||f->push>=0)return EOF;f->push=(unsigned char)c;f->eof=0;return f->push;}
char *fgets(char*s,int n,FILE*f){if(n<=0)return NULL;int i=0;if(n==1){*s=0;return s;}while(i<n-1){int c=fgetc(f);if(c==EOF)break;s[i++]=c;if(c=='\n')break;}s[i]=0;return i?s:NULL;}
int fputc(int c,FILE*f){unsigned char v=c;return fwrite(&v,1,1,f)==1?v:EOF;}
int putc(int c,FILE*f){return fputc(c,f);}int putchar(int c){return fputc(c,stdout);}
int fputs(const char*s,FILE*f){size_t n=strlen(s);return fwrite(s,1,n,f)==n?0:EOF;}
int puts(const char*s){return fputs(s,stdout)<0||putchar('\n')==EOF?EOF:0;}
int fseek(FILE*f,long n,int w){if(fflush(f)<0)return -1;if(w==SEEK_CUR&&f->push>=0)n--;if(lseek(f->fd,n,w)<0)return -1;f->eof=0;f->push=-1;return 0;}
long ftell(FILE*f){if(fflush(f)<0)return -1;long n=lseek(f->fd,0,SEEK_CUR);return n<0?n:n-(f->push>=0);}
/* Integer/string formatting. Unsupported conversions fail explicitly. */
typedef struct {char *buf;size_t cap,n;FILE *file;int fail;} sink;
static void emit(sink*s,char c){if(s->file){if(fputc(c,s->file)==EOF)s->fail=1;}else if(s->cap&&s->n<s->cap-1)s->buf[s->n]=c;s->n++;}
static void repeat(sink*s,char c,int n){while(n-->0)emit(s,c);}
static int format(sink*s,const char*f,va_list ap){
 while(*f){if(*f!='%'){emit(s,*f++);continue;}f++;if(*f=='%'){emit(s,*f++);continue;}
 int left=0,zero=0,width=0,prec=-1,len=0;
 while(*f=='-'||*f=='0'){if(*f=='-')left=1;else zero=1;f++;}
 if(*f=='*'){width=va_arg(ap,int);f++;if(width<0){left=1;width=width<-4096?4096:-width;}}
 else while(*f>='0'&&*f<='9'){if(width<4096)width=width*10+*f-'0';f++;}
 if(*f=='.'){f++;prec=0;if(*f=='*'){prec=va_arg(ap,int);f++;}else while(*f>='0'&&*f<='9'){if(prec<4096)prec=prec*10+*f-'0';f++;}}
 if(width>4096||prec>4096){errno=EOVERFLOW;return -1;}
 if(*f=='l'){len=1;f++;if(*f=='l'){len=2;f++;}}else if(*f=='z'){len=1;f++;}
 char c=*f;if(!c){errno=EINVAL;return -1;}f++;
 if(c=='s'||c=='c'){char v=(char)0;const char*p;if(c=='s'){p=va_arg(ap,const char*);if(!p)p="(null)";}else{v=va_arg(ap,int);p=&v;}
 int n=c=='c'?1:(int)(prec>=0?strnlen(p,prec):strlen(p));if(!left)repeat(s,' ',width-n);for(int i=0;i<n;i++)emit(s,p[i]);if(left)repeat(s,' ',width-n);continue;}
 if(c!='d'&&c!='i'&&c!='u'&&c!='x'&&c!='X'&&c!='o'&&c!='p'){errno=ENOTSUP;return -1;}
 unsigned long long u;int sign=0,prefix=c=='p'?2:0;
 if(c=='d'||c=='i'){long long v=len==2?va_arg(ap,long long):len?va_arg(ap,long):va_arg(ap,int);sign=v<0;u=sign?0-(unsigned long long)v:(unsigned long long)v;}
 else if(c=='p')u=(uintptr_t)va_arg(ap,void*);
 else u=len==2?va_arg(ap,unsigned long long):len?va_arg(ap,unsigned long):va_arg(ap,unsigned);
 int base=(c=='x'||c=='X'||c=='p')?16:c=='o'?8:10;char b[32];int n=0;
 if(u||prec!=0)do{b[n++]=(c=='X'?"0123456789ABCDEF":"0123456789abcdef")[u%base];u/=base;}while(u);
 int z=prec>n?prec-n:0,pad=width-n-z-sign-prefix;if(!left&&(!zero||prec>=0))repeat(s,' ',pad);
 if(sign)emit(s,'-');
 if(prefix){emit(s,'0');emit(s,'x');}if(!left&&zero&&prec<0)repeat(s,'0',pad);repeat(s,'0',z);while(n)emit(s,b[--n]);if(left)repeat(s,' ',pad);
 }
 return s->fail?-1:(int)s->n;
}
int vsnprintf(char*b,size_t n,const char*f,va_list ap){sink s={b,n,0,NULL,0};int r=format(&s,f,ap);if(n)b[s.n<n?s.n:n-1]=0;return r;}
int snprintf(char*b,size_t n,const char*f,...){va_list ap;va_start(ap,f);int r=vsnprintf(b,n,f,ap);va_end(ap);return r;}
int fprintf(FILE*p,const char*f,...){va_list ap;va_start(ap,f);sink s={NULL,0,0,p,0};int r=format(&s,f,ap);va_end(ap);return r;}
int printf(const char*f,...){va_list ap;va_start(ap,f);sink s={NULL,0,0,stdout,0};int r=format(&s,f,ap);va_end(ap);return r;}

int vfprintf(FILE *p,const char *f,va_list ap){sink s={NULL,0,0,p,0};return format(&s,f,ap);}
int vprintf(const char *f,va_list ap){return vfprintf(stdout,f,ap);}
int vsprintf(char *p,const char *f,va_list ap){return vsnprintf(p,(size_t)-1,f,ap);}
int sprintf(char *p,const char *f,...){va_list ap;va_start(ap,f);int r=vsprintf(p,f,ap);va_end(ap);return r;}
void perror(const char *s){int e=errno;if(s&&*s)fprintf(stderr,"%s: ",s);fprintf(stderr,"%s\n",strerror(e));errno=e;}
void rewind(FILE *p){(void)fseek(p,0,SEEK_SET);clearerr(p);}
