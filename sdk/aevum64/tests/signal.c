#include <signal.h>
#include <setjmp.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
static volatile sig_atomic_t seen,children;
static sigjmp_buf recovery;
static void handler(int n){if(n==SIGUSR1)seen++;}
static void child_handler(int n){if(n==SIGCHLD)children++;}
static void jump_handler(int n){if(n==SIGUSR2)siglongjmp(recovery,7);}
static int compare(const void*a,const void*b)
{int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);}
#define CHECK(x) do{if(!(x)){printf("[FAIL] signal/SDK line %d errno %d\n",__LINE__,errno);return 1;}}while(0)
int main(void)
{
    int items[]={9,-2,1,1,0,2147483647,-2147483647-1,5};
    qsort(items,8,sizeof(int),compare);
    for(int i=1;i<8;i++)CHECK(items[i-1]<=items[i]);
    int key=5;CHECK(bsearch(&key,items,8,sizeof(int),compare)!=NULL);
    key=13;CHECK(bsearch(&key,items,8,sizeof(int),compare)==NULL);
    CHECK(strspn("abc123","abc")==3&&strcspn("abc123","123")==3);
    CHECK(signal(SIGUSR1,handler)!=SIG_ERR);
    CHECK(raise(SIGUSR1)==0&&seen==1);
    sigset_t set,pending;
    CHECK(!sigemptyset(&set)&&!sigaddset(&set,SIGUSR1));
    CHECK(!sigprocmask(SIG_BLOCK,&set,NULL));
    CHECK(!raise(SIGUSR1)&&!raise(SIGUSR1)&&seen==1);
    CHECK(!sigpending(&pending)&&sigismember(&pending,SIGUSR1)==1);
    CHECK(!sigprocmask(SIG_UNBLOCK,&set,NULL)&&seen==2);
    CHECK(signal(SIGUSR1,SIG_IGN)!=SIG_ERR&&!raise(SIGUSR1)&&seen==2);
    CHECK(signal(SIGKILL,handler)==SIG_ERR&&errno==EINVAL);
    CHECK(signal(SIGUSR1,handler)!=SIG_ERR);
    CHECK(signal(SIGUSR2,jump_handler)!=SIG_ERR);
    int result=sigsetjmp(recovery,1);
    if(!result){raise(SIGUSR2);return 2;}
    CHECK(result==7);
    CHECK(!sigprocmask(SIG_SETMASK,NULL,&pending)&&sigismember(&pending,SIGUSR2)==0);
    CHECK(!raise(SIGUSR1)&&seen==3);
    CHECK(setlocale(LC_ALL,"C")&&localeconv()->decimal_point[0]=='.');
    CHECK(!setlocale(LC_ALL,"unsupported-Aevum-locale"));
    CHECK(!strcoll("abc","abc")&&strcoll("abc","abd")<0);
    int endpoints[2];CHECK(pipe(endpoints)==0);
    CHECK(!close(endpoints[0]));
    CHECK(signal(SIGPIPE,SIG_IGN)!=SIG_ERR);
    CHECK(write(endpoints[1],"x",1)==-1&&errno==EPIPE);
    CHECK(!close(endpoints[1]));
    CHECK(signal(SIGCHLD,child_handler)!=SIG_ERR);
    int parent=getpid(),status=0;
    pid_t p=fork();CHECK(p>=0);
    if(!p){if(getppid()!=parent)_exit(98);_exit(99);}
    CHECK(!kill(p,SIGTERM));
    CHECK(waitpid(p,&status,0)==p&&WIFSIGNALED(status)&&WTERMSIG(status)==SIGTERM);
    CHECK(children==1);
    p=fork();CHECK(p>=0);
    if(!p){if(getppid()!=parent||raise(SIGUSR1)||seen!=4)_exit(98);_exit(42);}
    CHECK(waitpid(p,&status,0)==p&&WIFEXITED(status)&&WEXITSTATUS(status)==42);
    CHECK(children==2);
    puts("[PASS] Native signal delivery, masks, siglongjmp, fork inheritance, SIGCHLD, wait status and qsort");
    return 0;
}
