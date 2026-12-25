#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static void (*output_callback)(const char *);

static char line[128];
static unsigned length;

void lua_set_output64(void (*callback)(const char *))
{
    output_callback=callback;
    length=0;
}

void lua_flush64(void)
{
    if(length && output_callback){
        line[length]=0;
        output_callback(line);
    }

    length=0;
}

void lua_output64(const char *s,size_t n)
{
    while(n--){
        char c=*s++;

        if(c=='\r')continue;

        if(c=='\n'){
            line[length]=0;

            if(output_callback)
                output_callback(line);

            length=0;
            continue;
        }

        if(c=='\t')c=' ';
        if(!c)c='?';

        line[length++]=c;

        if(length==127)
            lua_flush64();
    }
}

void lua_error_output64(const char *format,
                        const char *message)
{
    char buffer[512];

    int n=snprintf(buffer,sizeof(buffer),
                   format,message);

    if(n<0)return;

    if(n>=sizeof(buffer))
        n=sizeof(buffer)-1;

    lua_output64(buffer,(size_t)n);
    lua_flush64();
}

unsigned int lua_seed64(void)
{
    unsigned int lo,hi;
    static unsigned int sequence;

    __asm__ volatile("rdtsc"
                     : "=a"(lo),"=d"(hi));

    unsigned int seed=lo^hi^(++sequence);

    seed^=seed<<13;
    seed^=seed>>17;
    seed^=seed<<5;

    return seed;
}
