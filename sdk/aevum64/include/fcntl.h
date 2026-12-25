#ifndef AEV_FCNTL_H
#define AEV_FCNTL_H
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x100
#define O_TRUNC 0x200
#define O_APPEND 0x400
int open(const char *,int,...);
#define F_DUPFD 1
#define F_GETFD 2
#define F_SETFD 3
#define F_GETFL 4
#define F_SETFL 5
#define F_DUPFD_CLOEXEC 6
#define FD_CLOEXEC 1
#define O_ACCMODE 3
#define O_NONBLOCK 0x800
#define O_NDELAY O_NONBLOCK
#define O_CLOEXEC 0x1000
#define O_EXCL 0x2000
int fcntl(int,int,...);
#endif
