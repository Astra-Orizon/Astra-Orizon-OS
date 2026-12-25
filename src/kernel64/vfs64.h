#ifndef AEVUM_VFS64_H
#define AEVUM_VFS64_H

#include <stddef.h>
#include <stdint.h>
#include "aevum_ioabi.h"

int vfs_open64(const char *path);
int vfs_close64(int fd);
long vfs_read64(int fd,void *buffer,size_t count);
int64_t vfs_seek64(int fd,int64_t offset,int whence);
int vfs_dup64(int fd);
int vfs_dup2_64(int oldfd,int newfd);

int vfs_terminal_init64(void);
long vfs_write64(int,const void *,size_t);
int vfs_pipe64(int output[2]);

typedef struct vfs_table64 vfs_table64;

vfs_table64 *vfs_current64(void);
vfs_table64 *vfs_table_create64(void);
vfs_table64 *vfs_table_clone64(const vfs_table64 *);
void vfs_table_select64(vfs_table64 *);
int vfs_table_destroy64(vfs_table64 *);

int vfs_fstat64(int,aev_stat_wire *);
int vfs_terminal_id64(int);
int aevum_file_stat64(const char *,aev_stat_wire *);
int vfs_fcntl64(int,int,long);
void vfs_cloexec64(void);
#endif
