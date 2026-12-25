#ifndef AEV_WAIT_H
#define AEV_WAIT_H
#include <sys/types.h>
#define WNOHANG 1
#define WIFEXITED(s) (((s)&127)==0)
#define WEXITSTATUS(s) (((s)>>8)&255)
#define WIFSIGNALED(s) (((s)&127)!=0)
#define WTERMSIG(s) ((s)&127)
pid_t waitpid(pid_t,int *,int);
pid_t wait(int *);
/* This cooperative scheduler never issues stop/continue wait events. */
#define WIFCONTINUED(s) ((s)==0xffff)
#define WIFSTOPPED(s) (((s)&255)==127)
#define WSTOPSIG(s) (((s)>>8)&255)
#endif
