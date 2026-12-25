#include "process_io64.h"
#include "process64.h"
#include "vfs64.h"
#include <errno.h>

int process_wait64(int pid,int *status)
{
    if(pid<=0){
        errno=EINVAL;
        return -1;
    }

    if(pid==process_pid64()){
        errno=EDEADLK;
        return -1;
    }

    for(;;){
        int result=process_reap64(pid,status);

        if(result<0)return -1;
        if(result==1)return pid;

        if(process_pid64()){
            process_yield64();
        }else{
            result=process_step64();

            if(result<0)return -1;

            if(result==0){
                errno=EDEADLK;
                return -1;
            }
        }
    }
}

long process_read64(int fd,void *buffer,size_t count)
{
    for(;;){
        long result=vfs_read64(fd,buffer,count);

        if(result>=0 || errno!=EAGAIN)
            return result;

        if(!process_pid64())
            return -1;

        process_yield64();
    }
}

long process_write64(int fd,const void *buffer,size_t count)
{
    for(;;){
        long result=vfs_write64(fd,buffer,count);

        if(result>=0 || errno!=EAGAIN)
            return result;

        if(!process_pid64())
            return -1;

        process_yield64();
    }
}
