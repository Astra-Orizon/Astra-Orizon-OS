#include <stddef.h>
#include <errno.h>

static void (*terminal_output64)(const char *);

static char lines[2][128];
static unsigned lengths[2];
static int raw64;
void stdio_set_raw64(int enabled)
{
    lengths[0]=lengths[1]=0;
    raw64=enabled;
}

void stdio_bind64(void (*output)(const char *))
{
    terminal_output64=output;
}

int stdio_isatty64(int fd)
{
    if(fd>=0 && fd<=2)
        return 1;

    errno=ENOTTY;
    return 0;
}

int stdio_flush64(int fd)
{
    if(fd!=1 && fd!=2){
        errno=EBADF;
        return -1;
    }

    unsigned index=fd-1;

    if(!terminal_output64){
        errno=ENODEV;
        return -1;
    }

    if(lengths[index]){
        lines[index][lengths[index]]=0;
        terminal_output64(lines[index]);
        lengths[index]=0;
    }

    return 0;
}

long stdio_write64(int fd,const void *buffer,
                   size_t count)
{
    if(fd!=1 && fd!=2){
        errno=EBADF;
        return -1;
    }

    if(!buffer && count){
        errno=EFAULT;
        return -1;
    }

    if(!terminal_output64){
        errno=ENODEV;
        return -1;
    }

    unsigned index=fd-1;
    const unsigned char *data=buffer;
    if(raw64){
        char chunk[129];
        size_t pos=0;
        while(pos<count){
            size_t n=count-pos;if(n>128)n=128;
            for(size_t i=0;i<n;i++)chunk[i]=data[pos+i]?(char)data[pos+i]:'?';
            chunk[n]=0;terminal_output64(chunk);pos+=n;
        }
        return (long)count;
    }

    for(size_t i=0;i<count;i++){
        unsigned char c=data[i];

        if(c=='\n'){
            lines[index][lengths[index]]=0;
            terminal_output64(lines[index]);
            lengths[index]=0;
            continue;
        }

        if(c=='\r')continue;
        if(c=='\t')c=' ';
        if(!c)c='?';

        lines[index][lengths[index]++]=c;

        if(lengths[index]==127)
            stdio_flush64(fd);
    }

    return (long)count;
}
