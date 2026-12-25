/* Included by desktop_apps.h after terminal_print64. The shell is a
 * persistent userspace process, not a second desktop command parser. */
#include "user_run64.h"
extern const unsigned char aev_desktop_bash_start[],aev_desktop_bash_end[];
extern void stdio_set_raw64(int);
extern void stdio_bind64(void (*)(const char *));
static int bash_busy64,bash_line_len64;
static unsigned bash_revision64,bash_drawn64;
static char bash_line64[128];
static unsigned char bash_keys64[1024];
static unsigned bash_read64,bash_write64;

static void desktop_bash_key64(unsigned char ch)
{
    if(bash_write64-bash_read64>=sizeof(bash_keys64)){
        terminal_print64("[Bash input queue full]");
        bash_revision64++;return;
    }
    bash_keys64[bash_write64++%sizeof(bash_keys64)]=ch;
}
static int desktop_bash_input64(void)
{
    if(bash_read64==bash_write64)return -1;
    return bash_keys64[bash_read64++%sizeof(bash_keys64)];
}
static void desktop_bash_flush_input64(void){bash_read64=bash_write64;}
static void desktop_bash_poll64(void){task_yield64();}
static void desktop_bash_line64(void)
{
    terminal_print64(bash_line64);
    bash_line_len64=0;bash_line64[0]=0;
}
static void desktop_bash_output64(const char *s)
{
    for(;*s;s++){
        unsigned char c=(unsigned char)*s;
        if(c=='\n'){desktop_bash_line64();continue;}
        if(c=='\r')continue;
        if(c==8||c==127){
            if(bash_line_len64)bash_line64[--bash_line_len64]=0;
            continue;
        }
        if(c==7)continue;
        unsigned n=c=='\t'?8-(unsigned)bash_line_len64%8:1;
        if(c=='\t')c=' ';
        if(c<32||c>126)c='?';
        while(n--){
            if(bash_line_len64==127)desktop_bash_line64();
            bash_line64[bash_line_len64++]=(char)c;
            bash_line64[bash_line_len64]=0;
        }
    }
    bash_revision64++;
}
static void desktop_bash_worker64(void)
{
    elf64_image im={0};
    user_result64 res={0};
    const char *argv[]={"BASH.AEV","--noprofile","--norc","--noediting","-i",NULL};
    const char *env[]={"OS=AevumOS","HOME=/","PWD=/","PATH=/","TERM=dumb",
        "PS1=bash> ","PS2=> ","LC_ALL=C","HISTFILE=",NULL};
    int rc=user_init64();
    if(!rc)rc=elf64_load64(aev_desktop_bash_start,
        (uintptr_t)aev_desktop_bash_end-(uintptr_t)aev_desktop_bash_start,&im);
    if(!rc)rc=elf64_stack64(&im,argv,env);
    if(!rc){
        user_set_exec_loader64(NULL);
        user_set_input64(desktop_bash_input64);
        user_set_poll64(desktop_bash_poll64,desktop_bash_flush_input64);
        stdio_set_raw64(1);
        rc=user_run64(&im,&res,desktop_bash_output64);
        stdio_set_raw64(0);
        stdio_bind64(NULL);
        user_set_poll64(NULL,NULL);
        user_set_input64(NULL);
    }
    elf64_release64(&im);
    if(bash_line_len64)desktop_bash_line64();
    char num[24];
    if(rc){
        terminal_print64("Bash could not start (native error number):");
        number64((unsigned long long)(rc<0?-(long long)rc:rc),num);
    }else{
        terminal_print64(res.fault==UINT32_MAX?"Bash exited, status:":"Bash faulted, status:");
        number64((unsigned long long)(unsigned)res.status,num);
    }
    terminal_print64(num);
    terminal_print64("Aevum Terminal: bash or lua <code>");
    bash_read64=bash_write64=0;bash_busy64=0;bash_revision64++;
}
static void desktop_bash_start64(void)
{
    if(bash_busy64)return;
    if(!task_start64(desktop_bash_worker64)){
        terminal_print64("Another background task is running; try again.");
        return;
    }
    bash_busy64=1;
    bash_read64=bash_write64=0;
    bash_line_len64=0;bash_line64[0]=0;
    terminal_print64("GNU Bash 5.3 - native AEV"); /* ASCII display replaces non-ASCII */
    bash_revision64++;
}
