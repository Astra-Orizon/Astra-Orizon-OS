#include <aevum.h>
#include <aevum_ioabi.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
static int cv(long r){if(r<0){errno=(int)-r;return -1;}return (int)r;}
static int loadstat(long sys,uint64_t a,struct stat *st)
{
    if(!st){errno=EFAULT;return -1;}
    aev_stat_wire wire;
    if(cv(aevum_call(sys,a,(uintptr_t)&wire,0)))return -1;
    memset(st,0,sizeof(*st));
    st->st_ino=wire.inode;st->st_size=wire.size;st->st_blocks=wire.blocks;
    st->st_mode=wire.mode;st->st_nlink=wire.nlink;st->st_blksize=512;
    st->st_atime=wire.atime;st->st_mtime=wire.mtime;st->st_ctime=wire.ctime;
    st->st_dev=1;
    return 0;
}
int stat(const char*p,struct stat*s){return loadstat(0xa016,(uintptr_t)p,s);}
int lstat(const char*p,struct stat*s){return stat(p,s);} /* FAT has no symlinks */
int fstat(int fd,struct stat*s){return loadstat(0xa017,fd,s);}
int access(const char *p,int m){
    if(m&~7){errno=EINVAL;return -1;}
    struct stat s;if(stat(p,&s))return -1;
    if(m&W_OK){errno=EROFS;return -1;}
    if(((m&R_OK)&&!(s.st_mode&S_IRUSR))||((m&X_OK)&&!(s.st_mode&S_IXUSR))){errno=EACCES;return -1;}
    return 0;
}
char *getcwd(char *p,size_t n){
    int owned=0;
    if(!p){if(!n)n=256;p=malloc(n);if(!p)return NULL;owned=1;}
    if(!n||cv(aevum_call(0xa018,(uintptr_t)p,n,0))){if(!n)errno=EINVAL;if(owned)free(p);return NULL;}
    return p;
}
int chdir(const char*p){return cv(aevum_call(0xa019,(uintptr_t)p,0,0));}
_Static_assert(sizeof(struct termios)==sizeof(aev_tty_wire),"TTY ABI");
int tcgetattr(int fd,struct termios*p){return cv(aevum_call(0xa01a,fd,(uintptr_t)p,0));}
int tcsetattr(int fd,int a,const struct termios*p){return cv(aevum_call(0xa01b,fd,a,(uintptr_t)p));}
int tcflush(int fd,int a){return cv(aevum_call(0xa01c,fd,a,0));}
int isatty(int fd){struct termios t;return tcgetattr(fd,&t)==0;}
unsigned alarm(unsigned n){long r=aevum_call(0xa01d,n,0,0);if(r<0){errno=(int)-r;return 0;}return (unsigned)r;}
/* This kernel has one identity, the local OS operator. */
uid_t getuid(void){return 0;} uid_t geteuid(void){return getuid();}
gid_t getgid(void){return 0;} gid_t getegid(void){return getgid();}
void bcopy(const void*a,void*b,size_t n){memmove(b,a,n);}
void bzero(void*p,size_t n){memset(p,0,n);}
int bcmp(const void*a,const void*b,size_t n){return memcmp(a,b,n);}
