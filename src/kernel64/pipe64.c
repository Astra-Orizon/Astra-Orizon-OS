#include "pipe64.h"
#include <errno.h>

static long pipe_error64(int error)
{
    errno=error;
    return -1;
}

void pipe_init64(pipe64_t *p)
{
    p->head=0;
    p->tail=0;
    p->used=0;
    p->readers=1;
    p->writers=1;
}

long pipe_read64(pipe64_t *p,
                 void *buffer,size_t count)
{
    if(!p->readers)
        return pipe_error64(EBADF);

    if(!count)return 0;

    if(!buffer)
        return pipe_error64(EFAULT);

    if(!p->used){
        if(!p->writers)return 0;
        return pipe_error64(EAGAIN);
    }

    if(count>p->used)
        count=p->used;

    unsigned char *out=buffer;

    for(size_t i=0;i<count;i++){
        out[i]=p->data[p->tail];

        p->tail=(p->tail+1)
            %PIPE64_CAPACITY;
    }

    p->used-=count;

    return (long)count;
}

long pipe_write64(pipe64_t *p,
                  const void *buffer,size_t count)
{
    if(!p->writers)
        return pipe_error64(EBADF);

    if(!count)return 0;

    if(!buffer)
        return pipe_error64(EFAULT);

    if(!p->readers)
        return pipe_error64(EPIPE);

    size_t space=PIPE64_CAPACITY-p->used;

    if(!space)
        return pipe_error64(EAGAIN);

    /* Preserve atomic writes up to 4096 bytes. */
    if(count<=4096 && count>space)
        return pipe_error64(EAGAIN);

    if(count>space)
        count=space;

    const unsigned char *in=buffer;

    for(size_t i=0;i<count;i++){
        p->data[p->head]=in[i];

        p->head=(p->head+1)
            %PIPE64_CAPACITY;
    }

    p->used+=count;

    return (long)count;
}

void pipe_close_reader64(pipe64_t *p)
{
    if(p->readers)p->readers--;
}

void pipe_close_writer64(pipe64_t *p)
{
    if(p->writers)p->writers--;
}
