/* Stage 9 tests run only in the opt-in VM kernel. */
#include "vfs64.h"
extern const unsigned char aev_desktop_bash_start[],aev_desktop_bash_end[];
extern void stdio_set_raw64(int);
extern void stdio_bind64(void (*)(const char *));
static char stage9_output64[32768];
static size_t stage9_outlen64,stage9_inputpos64;
static unsigned stage9_pollcount64,stage9_inputcalls64;
static uintptr_t stage9_cr364;
static vfs_table64 *stage9_files64;
static int stage9_context_good64;
static const char stage9_inputtext64[]=
    "case \"$BASH_VERSION\" in 5.3.*) echo \"[VER:$((6*7))]\";; esac\n"
    "x=19\n"
    "echo \"[PERSIST:$((x+23))]\"\n"
    "f(){ echo \"[FUNC:$((6*7))]\"; }\n"
    "f\n"
    "set -o pipefail\n"
    "false | true\n"
    "echo \"[PIPE:$?]\"\n"
    "echo \"[SUB:$(echo native)]\"\n"
    "echo \"[EDIT:4x\1772]\"\n"
    "exit 37\n";
static int stage9_has64(const char *needle)
{
    for(size_t i=0;i<stage9_outlen64;i++){
        size_t j=0;while(needle[j]&&i+j<stage9_outlen64&&stage9_output64[i+j]==needle[j])j++;
        if(!needle[j])return 1;
    }
    return 0;
}
static int stage9_input64(void)
{
    /* Simulate an idle desktop between successive keystrokes. */
    if((++stage9_inputcalls64&1)||!stage9_inputtext64[stage9_inputpos64])return -1;
    return (unsigned char)stage9_inputtext64[stage9_inputpos64++];
}
static void stage9_flush_input64(void)
{
    /* Future synthetic keyboard events have not arrived yet. */
}
static void stage9_poll64(void)
{
    uintptr_t cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    if(cr3!=stage9_cr364||vfs_current64()!=stage9_files64)stage9_context_good64=0;
    stage9_pollcount64++;
}
static void stage9_capture64(const char *s)
{
    out64(s); /* live serial diagnostics even if application later stalls */
    for(;*s;s++)if(stage9_outlen64+1<sizeof(stage9_output64))
        stage9_output64[stage9_outlen64++]=*s;
    stage9_output64[stage9_outlen64]=0;
}
static int stage9_one64(const char *name,const char *cmd,const char *marker,int expected)
{
    elf64_image im={0};user_result64 res={0};
    const char *script[]={"BASH.AEV","--noprofile","--norc","-c",cmd,NULL};
    const char *interactive[]={"BASH.AEV","--noprofile","--norc","--noediting","-i",NULL};
    const char *env[]={"OS=AevumOS","HOME=/","PWD=/","PATH=/","TERM=dumb",
         "PS1=AEVUM9> ","PS2=> ","LC_ALL=C","HISTFILE=",NULL};
    stage9_outlen64=stage9_inputpos64=stage9_inputcalls64=stage9_pollcount64=0;
    stage9_output64[0]=0;stage9_context_good64=1;
    __asm__ volatile("mov %%cr3,%0":"=r"(stage9_cr364));
    stage9_files64=vfs_current64();
    out64("\r\n[RUN] STAGE9 ");out64(name);out64("\r\n");
    int rc=elf64_load64(aev_desktop_bash_start,
        (uintptr_t)aev_desktop_bash_end-(uintptr_t)aev_desktop_bash_start,&im);
    if(!rc)rc=elf64_stack64(&im,cmd?script:interactive,env);
    if(!rc){
        user_set_exec_loader64(NULL);
        user_set_input64(cmd?NULL:stage9_input64);
        user_set_poll64(stage9_poll64,stage9_flush_input64);
        stdio_set_raw64(1);
        rc=user_run64(&im,&res,stage9_capture64);
        stdio_set_raw64(0);stdio_bind64(NULL);
        user_set_poll64(NULL,NULL);user_set_input64(NULL);
    }
    elf64_release64(&im);
    int good=!rc&&res.status==expected&&res.fault==UINT32_MAX&&stage9_context_good64&&stage9_has64(marker);
    if(!cmd)good=good&&stage9_pollcount64>20&&stage9_has64("AEVUM9> ")
        &&stage9_has64("[VER:42]")&&stage9_has64("[FUNC:42]")
        &&stage9_has64("[PIPE:1]")&&stage9_has64("[SUB:native]")
        &&stage9_has64("[EDIT:42]")&&!stage9_inputtext64[stage9_inputpos64];
    out64("\r\n");
    out64(good?"[PASS] STAGE9 ":"[FAIL] STAGE9 ");out64(name);
    out64(" status=");hex64((uint64_t)(int64_t)res.status);
    out64(" fault=");hex64(res.fault);out64(" rc=");hex64((uint64_t)(int64_t)rc);
    out64(" yields=");hex64(stage9_pollcount64);out64("\r\n");
    return good;
}
static int stage9_bash_tests64(void)
{
    int good=1;
    good &= stage9_one64("STARTUP","case \"$BASH_VERSION\" in 5.3.*) echo '[VERSION_OK]';; *) exit 10;; esac","[VERSION_OK]",0);
    good &= stage9_one64("VARIABLES","x='native Aevum'; export x; [[ \"$x\" == 'native Aevum' ]] && echo '[VAR_OK]'","[VAR_OK]",0);
    good &= stage9_one64("ARITHMETIC","x=21; ((x*=2)); [[ $x == 42 ]] && echo '[ARITH_OK]'","[ARITH_OK]",0);
    good &= stage9_one64("LOOPS","s=0; for x in 1 2 3 4; do ((s+=x)); done; [[ $s == 10 ]] && echo '[LOOP_OK]'","[LOOP_OK]",0);
    good &= stage9_one64("EXIT_STATUS","false; [[ $? == 1 ]] || exit 14; echo '[EXIT_OK]'; exit 37","[EXIT_OK]",37);
    good &= stage9_one64("SUBSTITUTION","x=$(echo native); [[ $x == native ]] && echo '[SUB_OK]'","[SUB_OK]",0);
    good &= stage9_one64("PIPELINE","set -o pipefail; echo native | (read -r x && [[ $x == native ]] && echo '[PIPE_OK]')","[PIPE_OK]",0);
    good &= stage9_one64("PIPE_STATUS","set -o pipefail; false | true; [[ $? == 1 ]] && echo '[PIPE_STATUS_OK]'","[PIPE_STATUS_OK]",0);
    good &= stage9_one64("INTERACTIVE",NULL,"[PERSIST:42]",37);
    /* A second isolated shell proves the previous session released its state. */
    good &= stage9_one64("RESTART","[[ -z ${x+x} ]] && echo '[RESTART_OK]'","[RESTART_OK]",0);
    out64(good?"[OK] AEVUM STAGE9 BASH TESTS PASSED\r\n":"[FAIL] AEVUM STAGE9 BASH TESTS FAILED\r\n");
    return good;
}
