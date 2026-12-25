#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <setjmp.h>
static jmp_buf jb;
static volatile int global=7;
static void check(int good,int stage){if(!good){printf("[RUNTIME FAIL] stage %d errno %d\n",stage,errno);_exit(stage);}}
int main(int argc,char **argv,char **env)
{
    (void)argv;(void)env;
    check(argc==1,10);
    char *p=malloc(128);check(p!=NULL,11);memset(p,0x35,128);
    char *q=realloc(p,4096);check(q&&q[127]==0x35,12);free(q);
    unsigned *z=calloc(64,sizeof(unsigned));check(z&&z[63]==0,13);free(z);
    check(!setenv("TEST","AevumOS",1)&&!strcmp(getenv("TEST"),"AevumOS"),14);
    char buf[32];check(snprintf(buf,sizeof(buf),"%s:%04d","native",42)==11&&!strcmp(buf,"native:0042"),15);
    if(!setjmp(jb))longjmp(jb,1);
    char input=0;check(aevum_console_read(&input,1)==1&&input=='Z',16);
    int f[2];check(pipe(f)==0,17);
    pid_t pid=fork();check(pid>=0,18);
    if(pid==0){
        global=99;
        check(close(f[0])==0,19);
        check(write(f[1],"pipe",4)==4,20);
        check(close(f[1])==0,21);
        char *args[]={"EXEC.AEV","child",NULL};char *envp[]={"TEST=exec",NULL};
        execve("EXEC.AEV",args,envp);
        _exit(22);
    }
    check(close(f[1])==0,23);
    char data[4];check(read(f[0],data,4)==4&&!memcmp(data,"pipe",4),24);
    check(read(f[0],data,1)==0,25);
    check(close(f[0])==0,26);
    int s;check(waitpid(pid,&s,0)==pid&&WIFEXITED(s)&&WEXITSTATUS(s)==42,27);
    check(global==7&&getpid()==1,28);
    puts("[PASS] C startup, heap, environment, formatting, setjmp, terminal input adapter, fork, pipe, exec, wait");
    return 0;
}
