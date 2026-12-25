#include "user_run64.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static void out64(const char *s)
{
    while(*s){
        unsigned char st;
        unsigned i;
        for(i=0;i<100000;i++){
            __asm__ volatile("inb %1,%0":"=a"(st):"Nd"((uint16_t)0x3fd));
            if(st&0x20)break;
        }
        if(i==100000)return;
        __asm__ volatile("outb %0,%1"::"a"((unsigned char)*s++),"Nd"((uint16_t)0x3f8));
    }
}
static void hex64(uint64_t n)
{
    char s[19]="0x0000000000000000";
    for(int i=17;i>=2;i--){s[i]="0123456789abcdef"[n&15];n>>=4;}
    out64(s);
}
static void stop64(unsigned code) __attribute__((noreturn));
static void stop64(unsigned code)
{
    /* Present only in the self-test VM image. */
    __asm__ volatile("outl %0,%1"::"a"(code),"Nd"((uint16_t)0xf4));
    for(;;)__asm__ volatile("cli; hlt");
}
#define FIX(n) extern const unsigned char aev_##n##_start[],aev_##n##_end[]
FIX(HELLO);FIX(UD);FIX(KREAD);FIX(CODEWRITE);FIX(STACKNX);FIX(BADPTR);
FIX(PORTIO);FIX(DATA);FIX(PIPE);FIX(FOREIGN);FIX(RUNTIME);FIX(EXEC);FIX(SIGNAL);FIX(IO);FIX(STAGE4);
#define TEST(n,s,f) {#n,aev_##n##_start,aev_##n##_end,s,f}
#define NOFAULT UINT32_MAX
static const struct {
    const char *name;
    const unsigned char *start,*end;
    int status;
    unsigned fault;
} tests[]={
    TEST(HELLO,0,NOFAULT),TEST(UD,134,6),TEST(KREAD,142,14),
    TEST(CODEWRITE,142,14),TEST(STACKNX,142,14),TEST(BADPTR,42,NOFAULT),
    TEST(PORTIO,141,13),TEST(DATA,0,NOFAULT),TEST(PIPE,0,NOFAULT),
    TEST(FOREIGN,134,6),TEST(RUNTIME,0,NOFAULT),TEST(SIGNAL,0,NOFAULT),TEST(IO,0,NOFAULT),TEST(STAGE4,0,NOFAULT),TEST(HELLO,0,NOFAULT)
};
static int test_exec_loader(const char *path,elf64_image *im)
{
    if(!strcmp(path,"STAGE4.AEV"))return elf64_load64(aev_STAGE4_start,(uintptr_t)aev_STAGE4_end-(uintptr_t)aev_STAGE4_start,im);
    if(strcmp(path,"EXEC.AEV"))return elf64_load_file64(path,im);
    return elf64_load64(aev_EXEC_start,(uintptr_t)aev_EXEC_end-(uintptr_t)aev_EXEC_start,im);
}
/* Deterministic adapter for the automated console-read test only. */
static int test_input(void){return 'Z';}
#include "bash_selftest64.inc"
void user_selftest64(void)
{
    out64("\r\n[AEVUM USERSPACE SELFTEST]\r\n");
    user_set_exec_loader64(test_exec_loader);
    user_set_input64(test_input);
    int rc=user_init64();
    if(rc){out64("[FAIL] CPU init ");hex64((uint64_t)(int64_t)rc);stop64(0x11);}
    out64("[PASS] Native GDT, TSS and IDT activated\r\n");
    for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);i++){
        elf64_image im={0};user_result64 res={0};
        const char *argv[]={tests[i].name,NULL};
        const char *env[]={"OS=AevumOS",NULL};
        size_t n=(uintptr_t)tests[i].end-(uintptr_t)tests[i].start;
        rc=elf64_load64(tests[i].start,n,&im);
        if(!rc)rc=elf64_stack64(&im,argv,env);
        if(!rc)rc=user_run64(&im,&res,out64);
        elf64_release64(&im);
        int good=!rc&&res.status==tests[i].status&&res.fault==tests[i].fault;
        if(i==2)good=good&&res.fault_address==0x10000000&&(res.fault_error&7)==5;
        if(i==3)good=good&&(res.fault_error&7)==7;
        if(i==4)good=good&&(res.fault_error&0x15)==0x15;
        if(tests[i].start==aev_HELLO_start)good=good&&res.syscalls==2;
        out64(good?"[PASS] ":"[FAIL] ");out64(tests[i].name);
        out64(" status=");hex64((uint64_t)(int64_t)res.status);
        out64(" fault=");hex64(res.fault);
        out64(" rc=");hex64((uint64_t)(int64_t)rc);out64("\r\n");
        if(!good)stop64(0x11);
    }
    if(!stage9_bash_tests64())stop64(0x11);
    out64("[OK] AEVUM NATIVE USERSPACE TESTS PASSED\r\n");
    stop64(0x10);
}
