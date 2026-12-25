#include "vfs64.h"
#include "pipe64.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define FD_MAX 64

extern int aevum_file_read64(
    const char *,unsigned char **,size_t *
);

enum {
    VFS_FILE,
    VFS_PIPE_READ,
    VFS_PIPE_WRITE,
    VFS_TERMINAL
};

extern long stdio_write64(int,const void *,size_t);
extern int stdio_flush64(int);

typedef struct {
    int type;
    int terminal;
    pipe64_t *pipe;
    unsigned char *data;
    size_t size;
    size_t position;
    unsigned references;
    unsigned status_flags;
    aev_stat_wire metadata;
} open_file64;

struct vfs_table64 {
    open_file64 *entries[FD_MAX];
    unsigned char fdflags[FD_MAX];
};

static struct vfs_table64 kernel_table64;

static struct vfs_table64 *current_table64=
    &kernel_table64;

#define descriptors (current_table64->entries)


static int fail64(int error)
{
    errno=error;
    return -1;
}

static int valid64(int fd)
{
    return fd>=0 && fd<FD_MAX &&
           descriptors[fd]!=0;
}

static int available64(void)
{
    for(int i=0;i<FD_MAX;i++)
        if(!descriptors[i])return i;

    return fail64(EMFILE);
}

int vfs_open64(const char *path)
{
    int fd=available64();

    if(fd<0)return -1;

    unsigned char *data;
    size_t length;

    int status=aevum_file_read64(
        path,&data,&length
    );

    if(status)
        return fail64(
            status==-1?ENOENT:
            status==-2?EIO:ENOMEM
        );

    open_file64 *file=malloc(sizeof(*file));

    if(!file){
        free(data);
        return fail64(ENOMEM);
    }

    file->type=VFS_FILE;
    file->pipe=0;
    file->terminal=-1;
    file->data=data;
    file->size=length;
    file->position=0;
    file->references=1;
    file->status_flags=0;
    memset(&file->metadata,0,sizeof(file->metadata));
    if(aevum_file_stat64(path,&file->metadata)){
        free(data);free(file);return fail64(EIO);
    }
    file->metadata.size=length;

    descriptors[fd]=file;

    return fd;
}

int vfs_close64(int fd)
{
    if(!valid64(fd))
        return fail64(EBADF);

    open_file64 *file=descriptors[fd];

    descriptors[fd]=0;
    current_table64->fdflags[fd]=0;

    if(--file->references==0){
        if(file->type==VFS_FILE)
            free(file->data);

        else if(file->type==VFS_TERMINAL)
            stdio_flush64(file->terminal);

        else if(file->pipe){
            pipe64_t *pipe=file->pipe;

            if(file->type==VFS_PIPE_READ)
                pipe_close_reader64(pipe);
            else
                pipe_close_writer64(pipe);

            if(!pipe->readers && !pipe->writers)
                free(pipe);
        }

        free(file);
    }

    return 0;
}

long vfs_read64(int fd,void *buffer,size_t count)
{
    if(!valid64(fd))
        return fail64(EBADF);

    if(!buffer && count)
        return fail64(EFAULT);

    open_file64 *file=descriptors[fd];

    if(file->type==VFS_PIPE_READ)
        return pipe_read64(file->pipe,buffer,count);

    if(file->type!=VFS_FILE)
        return fail64(EBADF);

    if(file->position>=file->size)
        return 0;

    size_t remaining=file->size-file->position;

    if(count>remaining)
        count=remaining;

    if(count){
        memcpy(buffer,
               file->data+file->position,
               count);

        file->position+=count;
    }

    return (long)count;
}

int64_t vfs_seek64(int fd,int64_t offset,int whence)
{
    if(!valid64(fd))
        return fail64(EBADF);

    open_file64 *file=descriptors[fd];

    if(file->type!=VFS_FILE)
        return fail64(ESPIPE);

    int64_t base;

    switch(whence){
        case 0: base=0; break;
        case 1: base=file->position; break;
        case 2: base=file->size; break;
        default: return fail64(EINVAL);
    }

    if(offset>0 && base>INT64_MAX-offset)
        return fail64(EOVERFLOW);

    if(offset<0 && offset < -base)
        return fail64(EINVAL);

    int64_t position=base+offset;

    file->position=(size_t)position;

    return position;
}

int vfs_dup64(int fd)
{
    if(!valid64(fd))
        return fail64(EBADF);

    int target=available64();

    if(target<0)return -1;

    descriptors[target]=descriptors[fd];
    descriptors[target]->references++;

    return target;
}

int vfs_dup2_64(int oldfd,int newfd)
{
    if(!valid64(oldfd) ||
       newfd<0 || newfd>=FD_MAX)
        return fail64(EBADF);

    if(oldfd==newfd)
        return newfd;

    if(valid64(newfd))
        vfs_close64(newfd);

    descriptors[newfd]=descriptors[oldfd];
    descriptors[newfd]->references++;

    return newfd;
}


int vfs_terminal_init64(void)
{
    for(int fd=0;fd<=2;fd++){
        if(descriptors[fd])continue;

        open_file64 *file=calloc(1,sizeof(*file));

        if(!file)return fail64(ENOMEM);

        file->type=VFS_TERMINAL;
        file->terminal=fd;
        file->references=1;

        descriptors[fd]=file;
    }

    return 0;
}

long vfs_write64(int fd,const void *buffer,size_t count)
{
    if(!valid64(fd))
        return fail64(EBADF);

    open_file64 *file=descriptors[fd];

    if(file->type==VFS_TERMINAL && file->terminal!=0)
        return stdio_write64(
            file->terminal,buffer,count);

    if(file->type==VFS_PIPE_WRITE)
        return pipe_write64(
            file->pipe,buffer,count);

    return fail64(EBADF);
}

int vfs_pipe64(int output[2])
{
    if(!output)return fail64(EFAULT);

    int reader=available64();

    if(reader<0)return -1;

    int writer=-1;

    for(int i=0;i<FD_MAX;i++){
        if(i!=reader && !descriptors[i]){
            writer=i;
            break;
        }
    }

    if(writer<0)return fail64(EMFILE);

    pipe64_t *pipe=malloc(sizeof(*pipe));
    open_file64 *r=calloc(1,sizeof(*r));
    open_file64 *w=calloc(1,sizeof(*w));

    if(!pipe || !r || !w){
        free(pipe);
        free(r);
        free(w);
        return fail64(ENOMEM);
    }

    pipe_init64(pipe);

    r->type=VFS_PIPE_READ;
    r->pipe=pipe;
    r->references=1;

    w->type=VFS_PIPE_WRITE;
    w->pipe=pipe;
    w->references=1;

    descriptors[reader]=r;
    descriptors[writer]=w;

    output[0]=reader;
    output[1]=writer;

    return 0;
}


vfs_table64 *vfs_current64(void)
{
    return current_table64;
}

vfs_table64 *vfs_table_create64(void)
{
    return calloc(1,sizeof(vfs_table64));
}

vfs_table64 *vfs_table_clone64(
    const vfs_table64 *source)
{
    if(!source){
        errno=EINVAL;
        return 0;
    }

    vfs_table64 *child=vfs_table_create64();

    if(!child){
        errno=ENOMEM;
        return 0;
    }

    for(int i=0;i<FD_MAX;i++){
        child->entries[i]=source->entries[i];
        child->fdflags[i]=source->fdflags[i];

        if(child->entries[i])
            child->entries[i]->references++;
    }

    return child;
}

void vfs_table_select64(vfs_table64 *table)
{
    current_table64=table?table:&kernel_table64;
}

int vfs_table_destroy64(vfs_table64 *table)
{
    if(!table || table==&kernel_table64)
        return fail64(EINVAL);

    if(table==current_table64)
        return fail64(EBUSY);

    vfs_table64 *previous=current_table64;

    current_table64=table;

    for(int i=0;i<FD_MAX;i++)
        if(descriptors[i])
            vfs_close64(i);

    current_table64=previous;

    free(table);

    return 0;
}

int vfs_terminal_id64(int fd)
{
    if(!valid64(fd))return -1;
    open_file64 *file=descriptors[fd];
    return file->type==VFS_TERMINAL?file->terminal:-1;
}
int vfs_fstat64(int fd,aev_stat_wire *st)
{
    if(!valid64(fd))return fail64(EBADF);
    open_file64 *f=descriptors[fd];
    if(f->type==VFS_FILE){*st=f->metadata;return 0;}
    memset(st,0,sizeof(*st));st->nlink=1;
    if(f->type==VFS_TERMINAL)st->mode=AEV_CHR|(f->terminal==0?0444:0222);
    else st->mode=AEV_FIFO|(f->type==VFS_PIPE_READ?0444:0222);
    return 0;
}

#include "aevum_stage4.h"
int vfs_fcntl64(int fd,int cmd,long arg)
{
    if(!valid64(fd))return fail64(EBADF);
    open_file64 *f=descriptors[fd];
    switch(cmd){
    case AEV_F_GETFD:return current_table64->fdflags[fd];
    case AEV_F_SETFD:
        if(arg&~AEV_FD_CLOEXEC)return fail64(EINVAL);
        current_table64->fdflags[fd]=arg;return 0;
    case AEV_F_GETFL:return f->status_flags|
        ((f->type==VFS_PIPE_WRITE||(f->type==VFS_TERMINAL&&f->terminal!=0))?1:0);
    case AEV_F_SETFL:
        if(arg&~(AEV_O_NONBLOCK|3))return fail64(ENOTSUP);
        f->status_flags=arg&AEV_O_NONBLOCK;return 0;
    case AEV_F_DUPFD:case AEV_F_DUPFD_CLOEXEC:
        if(arg<0||arg>=FD_MAX)return fail64(EINVAL);
        for(int i=(int)arg;i<FD_MAX;i++)if(!descriptors[i]){
            descriptors[i]=f;f->references++;
            current_table64->fdflags[i]=cmd==AEV_F_DUPFD_CLOEXEC?AEV_FD_CLOEXEC:0;
            return i;
        }
        return fail64(EMFILE);
    default:return fail64(EINVAL);
    }
}
void vfs_cloexec64(void)
{
    for(int i=0;i<FD_MAX;i++)
        if(descriptors[i]&&(current_table64->fdflags[i]&AEV_FD_CLOEXEC))vfs_close64(i);
}
