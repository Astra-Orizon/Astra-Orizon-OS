#ifndef AEV_UNISTD_H
#define AEV_UNISTD_H
#include <sys/types.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
extern char **environ;
ssize_t read(int,void *,size_t);
ssize_t write(int,const void *,size_t);
int close(int);
off_t lseek(int,off_t,int);
int dup(int);
int dup2(int,int);
int pipe(int [2]);
pid_t getpid(void);
pid_t fork(void);
int execve(const char *,char *const [],char *const []);
void _exit(int) __attribute__((noreturn));
int aevum_yield(void);
ssize_t aevum_console_read(void *,size_t);
pid_t getppid(void);
int execv(const char *,char *const []);
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
int isatty(int);
int access(const char *,int);
char *getcwd(char *,size_t);
int chdir(const char *);
unsigned alarm(unsigned);
uid_t getuid(void);
uid_t geteuid(void);
gid_t getgid(void);
gid_t getegid(void);
unsigned sleep(unsigned);
int setuid(uid_t);int seteuid(uid_t);int setgid(gid_t);int setegid(gid_t);
char *ttyname(int);
int unlink(const char *);int rmdir(const char *);
int link(const char *,const char *);
int gethostname(char *,size_t);
long sysconf(int);
#define _SC_CLK_TCK 1
#define _SC_OPEN_MAX 2
#define _SC_PAGESIZE 3
#define _SC_PAGE_SIZE _SC_PAGESIZE
#endif
