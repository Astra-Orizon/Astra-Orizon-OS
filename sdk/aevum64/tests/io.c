#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <signal.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static volatile sig_atomic_t fired;
static void onalarm(int sig){if(sig==SIGALRM)fired++;}
#define CHECK(x) do{if(!(x)){printf("[FAIL] I/O line %d errno %d\n",__LINE__,errno);return 1;}}while(0)
int main(void)
{
    struct stat st;
    CHECK(stat("/",&st)==0&&S_ISDIR(st.st_mode));
    CHECK(access("/",R_OK|X_OK)==0&&access("/",W_OK)==-1&&errno==EROFS);
    char path[32];CHECK(getcwd(path,sizeof(path))&&strcmp(path,"/")==0);
    CHECK(chdir("/./")==0&&chdir("..")==0);
    CHECK(fstat(0,&st)==0&&S_ISCHR(st.st_mode)&&isatty(0));
    CHECK(fstat(63,&st)==-1&&errno==EBADF);
    int p[2];CHECK(pipe(p)==0&&fstat(p[0],&st)==0&&S_ISFIFO(st.st_mode));
    CHECK(!isatty(p[0])&&errno==ENOTTY);
    FILE *out=fdopen(p[1],"w");CHECK(out);
    char buffer[32];CHECK(setvbuf(out,buffer,_IOLBF,sizeof(buffer))==0);
    CHECK(fputs("hello",out)==0);char data[8];
    CHECK(read(p[0],data,sizeof(data))==-1&&errno==EAGAIN);
    CHECK(fputs("\n",out)==0&&read(p[0],data,sizeof(data))==6&&!memcmp(data,"hello\n",6));
    CHECK(fclose(out)==0&&close(p[0])==0);
    struct termios t,old;CHECK(tcgetattr(0,&old)==0);t=old;
    t.c_lflag=0;t.c_iflag=0;
    CHECK(tcsetattr(0,TCSANOW,&t)==0);
    int fd=dup(0);CHECK(fd>=3&&isatty(fd));
    char c=0;CHECK(read(fd,&c,1)==1&&c=='Z');
    CHECK(close(fd)==0&&tcsetattr(0,TCSANOW,&old)==0);
    CHECK(signal(SIGALRM,onalarm)!=SIG_ERR);
    errno=0;CHECK(alarm(1)==0&&errno==0);
    while(!fired)aevum_yield();
    CHECK(fired==1&&alarm(0)==0);
    puts("[PASS] Native stat, cwd, access, descriptor metadata, buffered streams, TTY and cooperative alarm");
    return 0;
}
