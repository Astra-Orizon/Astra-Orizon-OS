#ifndef AEVUM_PROCESS_IO64_H
#define AEVUM_PROCESS_IO64_H

#include <stddef.h>

int process_wait64(int pid,int *status);
long process_read64(int fd,void *buffer,size_t count);
long process_write64(int fd,const void *buffer,size_t count);

#endif
