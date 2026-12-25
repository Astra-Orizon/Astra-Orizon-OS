#ifndef AEVUM_IOABI_H
#define AEVUM_IOABI_H
#include <stdint.h>
enum { AEV_REG=0100000, AEV_DIR=0040000, AEV_CHR=0020000, AEV_FIFO=0010000 };
typedef struct {
    uint64_t inode,size,blocks,atime,mtime,ctime;
    uint32_t mode,nlink;
} aev_stat_wire;
typedef struct {
    uint32_t iflag,oflag,cflag,lflag;
    unsigned char cc[16];
} aev_tty_wire;
#endif
