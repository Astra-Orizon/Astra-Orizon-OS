#ifndef AEVUM_SIGNAL_H
#define AEVUM_SIGNAL_H
#include <sys/types.h>
#include <aevum_signal_numbers.h>
typedef int sig_atomic_t;
typedef void (*sighandler_t)(int);
typedef sighandler_t sig_t;
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)
#define SIG_BLOCK 0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2
#define SA_RESTART 1
#define SA_RESETHAND 2
#define SA_NOCLDSTOP 4
#define SA_NODEFER 8
#define SA_SIGINFO 16
#define SA_NOCLDWAIT 32
struct sigaction {
    sighandler_t sa_handler;
    sigset_t sa_mask;
    int sa_flags;
};
int sigemptyset(sigset_t *);
int sigfillset(sigset_t *);
int sigaddset(sigset_t *,int);
int sigdelset(sigset_t *,int);
int sigismember(const sigset_t *,int);
int sigaction(int,const struct sigaction *,struct sigaction *);
int sigprocmask(int,const sigset_t *,sigset_t *);
int sigpending(sigset_t *);
sighandler_t signal(int,sighandler_t);
int kill(pid_t,int);
int raise(int);
#endif
