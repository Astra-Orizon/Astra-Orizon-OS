#ifndef AEVUM_PIPE64_H
#define AEVUM_PIPE64_H

#include <stddef.h>

#define PIPE64_CAPACITY 16384

typedef struct {
    unsigned char data[PIPE64_CAPACITY];
    size_t head;
    size_t tail;
    size_t used;
    unsigned readers;
    unsigned writers;
} pipe64_t;

void pipe_init64(pipe64_t *p);
long pipe_read64(pipe64_t *p,void *buffer,size_t count);
long pipe_write64(pipe64_t *p,const void *buffer,size_t count);
void pipe_close_reader64(pipe64_t *p);
void pipe_close_writer64(pipe64_t *p);

#endif
