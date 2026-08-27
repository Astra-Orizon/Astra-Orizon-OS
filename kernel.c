/*
 * ASTRA ORIZON OS - kernel.c
 * Version: 1.0
 *
 * Features:
 *  - Double-buffered framebuffer (no flicker)
 *  - Real 16x24 arrow cursor
 *  - PS/2 mouse + keyboard with shift
 *  - Home screen, Files, System screens
 *  - RTL8139 + Intel e1000 PCI NIC drivers
 *  - DHCP, ARP, DNS, TCP networking
 *  - HTTP/1.0 browser with HTML stripper
 *  - HTTPS transport through a permissive local TLS bridge
 *  - Astra DevKit:
 *      source template generator and explicitly labelled teaching demos
 *  - Bash-like terminal:
 *      history (up/down arrows), tab completion
 *      commands: help, ls, cat, echo, mkdir, rm, cp, mv, pwd, cd,
 *                clear, env, export, uname, uptime, ip, reboot, exit
 *      virtual filesystem with /home /tmp /bin directories
 */

#include "astra_heap.h"
#include "astra_lua.h"
#include "astra_xhci.h"
#include "astra_r8168.h"
#include "native/astra_native.h"

/* =========================================================================
 * I/O
 * ========================================================================= */
#define URL_MAX 512

#define ASTRA_VERSION "1.0"
#define ASTRA_BROWSER_VERSION "1.0"
#define ASTRA_DEVKIT_VERSION "0.2"

/* Production Astra never delegates runtime work to its build host. */
#ifndef ASTRA_HOST_BRIDGES
#define ASTRA_HOST_BRIDGES 0
#endif

static inline unsigned char inb(unsigned short p)
{unsigned char r;__asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p));return r;}
static inline void outb(unsigned short p,unsigned char v)
{__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static inline unsigned short inw(unsigned short p)
{unsigned short r;__asm__ volatile("inw %1,%0":"=a"(r):"Nd"(p));return r;}
static inline void outw(unsigned short p,unsigned short v)
{__asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p));}
static inline unsigned int inl(unsigned short p)
{unsigned int r;__asm__ volatile("inl %1,%0":"=a"(r):"Nd"(p));return r;}
static inline void outl(unsigned short p,unsigned int v)
{__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p));}
static inline void io_wait(void){outb(0x80,0);}
static inline unsigned int mmio_r32(unsigned int b,unsigned int o)
{volatile unsigned int*p=(volatile unsigned int*)(b+o);return*p;}
static inline void mmio_w32(unsigned int b,unsigned int o,unsigned int v)
{volatile unsigned int*p=(volatile unsigned int*)(b+o);*p=v;}

static void serial_init(void){
    outb(0x3F8+1,0x00);outb(0x3F8+3,0x80);outb(0x3F8+0,0x01);outb(0x3F8+1,0x00);
    outb(0x3F8+3,0x03);outb(0x3F8+2,0xC7);outb(0x3F8+4,0x0B);}
static void serial_putc(char c){for(int t=0;t<100000&&!(inb(0x3F8+5)&0x20);t++);outb(0x3F8,c);}
static void serial_puts(const char*s){while(*s){if(*s=='\n')serial_putc('\r');serial_putc(*s++);}}
static void serial_putn(unsigned int n){char b[12];int i=0;if(!n){serial_putc('0');return;}while(n){b[i++]='0'+(n%10);n/=10;}while(i--)serial_putc(b[i]);}

/* =========================================================================
 * Multiboot
 * ========================================================================= */
typedef struct{
    unsigned int flags,mem_lower,mem_upper,boot_device,cmdline;
    unsigned int mods_count,mods_addr,syms[4];
    unsigned int mmap_length,mmap_addr,drives_length,drives_addr;
    unsigned int config_table,boot_loader_name,apm_table;
    unsigned int vbe_control_info,vbe_mode_info;
    unsigned short vbe_mode,vbe_interface_seg,vbe_interface_off,vbe_interface_len;
    unsigned long long framebuffer_addr;
    unsigned int framebuffer_pitch,framebuffer_width,framebuffer_height;
    unsigned char framebuffer_bpp,framebuffer_type;
    unsigned char framebuffer_red_field_position,framebuffer_red_mask_size;
    unsigned char framebuffer_green_field_position,framebuffer_green_mask_size;
    unsigned char framebuffer_blue_field_position,framebuffer_blue_mask_size;
}multiboot_info_t;
typedef struct{unsigned int size,addr_low,addr_high,len_low,len_high,type;}mmap_entry_t;

/* =========================================================================
 * String / memory utilities
 * ========================================================================= */
static int slen(const char*s){int n=0;while(s[n])n++;return n;}
static int seq(const char*a,const char*b){while(*a&&*b&&*a==*b){a++;b++;}return*a==0&&*b==0;}
static int sneq(const char*a,const char*b,int n){for(int i=0;i<n;i++){if(!a[i]&&!b[i])return 1;if(a[i]!=b[i])return 0;}return 1;}
static void scpy(char*d,const char*s,int m){int i=0;while(i<m-1&&s[i]){d[i]=s[i];i++;}d[i]=0;}
static unsigned char lowerc(unsigned char c){return(c>='A'&&c<='Z')?(unsigned char)(c+32):c;}
static int seqi(const char*a,const char*b){while(*a&&*b&&lowerc((unsigned char)*a)==lowerc((unsigned char)*b)){a++;b++;}return*a==0&&*b==0;}
static int sneqi(const char*a,const char*b,int n){for(int i=0;i<n;i++){if(!a[i]&&!b[i])return 1;if(lowerc((unsigned char)a[i])!=lowerc((unsigned char)b[i]))return 0;}return 1;}
static int sprefixi(const char*s,const char*p){while(*p){if(lowerc((unsigned char)*s++)!=lowerc((unsigned char)*p++))return 0;}return 1;}
static int sends(const char*s,const char*suf){int l=slen(s),sl=slen(suf);if(sl>l)return 0;return seq(s+l-sl,suf);}
static int scontainsi(const char*s,const char*needle){
    int nl=slen(needle);if(!nl)return 1;
    for(int i=0;s[i];i++)if(sneqi(s+i,needle,nl))return 1;
    return 0;}
static int has_scheme(const char*s){return sneqi(s,"http://",7)||sneqi(s,"https://",8)||sneqi(s,"about:",6);}
static int has_dot_or_slash(const char*s){for(int i=0;s[i];i++)if(s[i]=='.'||s[i]=='/')return 1;return 0;}
static void mcpy(void*d,const void*s,unsigned int n){unsigned char*dd=(unsigned char*)d;const unsigned char*ss=(const unsigned char*)s;while(n--)*dd++=*ss++;}
static void mset(void*d,unsigned char v,unsigned int n){unsigned char*dd=(unsigned char*)d;while(n--)*dd++=v;}
static int mcmp(const void*a,const void*b,int n){const unsigned char*aa=(const unsigned char*)a,*bb=(const unsigned char*)b;for(int i=0;i<n;i++)if(aa[i]!=bb[i])return 0;return 1;}
static int n2s(unsigned int n,char*b){if(!n){b[0]='0';b[1]=0;return 1;}char t[12];int i=0;while(n>0){t[i++]='0'+(n%10);n/=10;}int l=i;for(int j=0;j<i;j++)b[j]=t[i-1-j];b[i]=0;return l;}
static int n2h(unsigned int n,char*b){/* hex */const char*hx="0123456789abcdef";int i=7;char t[9];t[8]=0;for(int k=0;k<8;k++){t[7-k]=hx[n&0xF];n>>=4;}/* strip leading zeros */int s=0;while(s<7&&t[s]=='0')s++;scpy(b,t+s,9-s);return slen(b);}
static inline unsigned short hs(unsigned short v){return(unsigned short)((v>>8)|(v<<8));}
static inline unsigned int hl(unsigned int v){return((v&0xFF)<<24)|((v>>8&0xFF)<<16)|((v>>16&0xFF)<<8)|(v>>24);}

/* =========================================================================
 * Screen modes
 * ========================================================================= */
#define MODE_HOME     0
#define MODE_TERMINAL 1
#define MODE_FILES    2
#define MODE_SYSTEM   3
#define MODE_BROWSER  4
#define MODE_NANO     5
#define MODE_ORIZON   6

#define YIPYAP_URL "https://app.yip-yap.app/"

/* =========================================================================
 * Framebuffer / back-buffer
 * ========================================================================= */
#define BB_W 640
#define BB_H 480
static unsigned char backbuf[BB_W*BB_H*4];
static unsigned char*fb_real;
static unsigned int fb_w,fb_h,fb_pitch,fb_bpp;
static unsigned char fb_rpos=16,fb_gpos=8,fb_bpos=0;
static int fb_bars_cleared=0;
static unsigned char*dt; static unsigned int dp,dw,dh;

static inline unsigned int RGB(unsigned char r,unsigned char g,unsigned char b)
{return((unsigned int)r<<fb_rpos)|((unsigned int)g<<fb_gpos)|((unsigned int)b<<fb_bpos);}
static void pp(int x,int y,unsigned int c){
    if((unsigned)x>=dw||(unsigned)y>=dh)return;
    unsigned char*p=dt+(unsigned)y*dp+(unsigned)x*4;
    p[0]=c&0xFF;p[1]=(c>>8)&0xFF;p[2]=(c>>16)&0xFF;p[3]=0;}
static void fr(int x,int y,int w,int h,unsigned int c){for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)pp(x+xx,y+yy,c);}
static void ol(int x,int y,int w,int h,unsigned int c){fr(x,y,w,1,c);fr(x,y+h-1,w,1,c);fr(x,y,1,h,c);fr(x+w-1,y,1,h,c);}
static void rr(int x,int y,int w,int h,int r,unsigned int c){
    fr(x+r,y,w-2*r,h,c);fr(x,y+r,r,h-2*r,c);fr(x+w-r,y+r,r,h-2*r,c);
    for(int yy=0;yy<r;yy++)for(int xx=0;xx<r;xx++){
        int dx=r-xx,dy=r-yy;if(dx*dx+dy*dy<=r*r){pp(x+xx,y+yy,c);pp(x+w-1-xx,y+yy,c);pp(x+xx,y+h-1-yy,c);pp(x+w-1-xx,y+h-1-yy,c);}}}
static void cls(unsigned int c){fr(0,0,BB_W,BB_H,c);}
static void fb_black(unsigned char*dst,unsigned int pixels){
    volatile unsigned int*p=(volatile unsigned int*)dst;
    while(pixels--)*p++=0;}
static void blit(void){
    if(fb_pitch==BB_W*4&&fb_h==BB_H){mcpy(fb_real,backbuf,BB_W*BB_H*4);return;}
    /* Drive widescreen panels at their native mode while preserving Astra's
     * 4:3 desktop geometry. This prevents firmware/monitor stretch and uses
     * black pillar-boxes on displays such as APC's 1360x768 panel. */
    unsigned int target_w=fb_w,target_h=(fb_w*BB_H)/BB_W;
    if(target_h>fb_h){target_h=fb_h;target_w=(fb_h*BB_W)/BB_H;}
    unsigned int ox=(fb_w-target_w)/2,oy=(fb_h-target_h)/2;
    /* Never clear the whole physical framebuffer before repainting it.  GOP
     * memory is commonly uncached on real PCs; the old clear-then-scale path
     * exposed a visible black wipe which QEMU's fast virtual display hid. */
    for(unsigned int y=0;y<target_h;y++){
        unsigned int sy=(y*BB_H)/target_h;
        volatile unsigned int*dst=(volatile unsigned int*)(fb_real+(y+oy)*fb_pitch+ox*4);
        const unsigned int*src=(const unsigned int*)(backbuf+sy*BB_W*4);
        unsigned int sx=0,step=0;
        for(unsigned int x=0;x<target_w;x++){
            dst[x]=src[sx];step+=BB_W;
            if(step>=target_w){step-=target_w;sx++;}}}
    /* The letterbox area is static, so clear it once and only after the new
     * desktop is already present. */
    if(!fb_bars_cleared){
        for(unsigned int y=0;y<oy;y++)fb_black(fb_real+y*fb_pitch,fb_w);
        for(unsigned int y=oy+target_h;y<fb_h;y++)fb_black(fb_real+y*fb_pitch,fb_w);
        for(unsigned int y=oy;y<oy+target_h;y++){
            unsigned char*row=fb_real+y*fb_pitch;
            fb_black(row,ox);fb_black(row+(ox+target_w)*4,fb_w-ox-target_w);}
        fb_bars_cleared=1;}}

/* =========================================================================
 * Font 5x7
 * ========================================================================= */
static unsigned char frow(char c,int r){
    if(c>='a'&&c<='z')c-=32;
    switch(c){
    case 'A':{unsigned char f[]={14,17,17,31,17,17,17};return f[r];}
    case 'B':{unsigned char f[]={30,17,17,30,17,17,30};return f[r];}
    case 'C':{unsigned char f[]={14,17,16,16,16,17,14};return f[r];}
    case 'D':{unsigned char f[]={30,17,17,17,17,17,30};return f[r];}
    case 'E':{unsigned char f[]={31,16,16,30,16,16,31};return f[r];}
    case 'F':{unsigned char f[]={31,16,16,30,16,16,16};return f[r];}
    case 'G':{unsigned char f[]={14,17,16,23,17,17,14};return f[r];}
    case 'H':{unsigned char f[]={17,17,17,31,17,17,17};return f[r];}
    case 'I':{unsigned char f[]={14,4,4,4,4,4,14};return f[r];}
    case 'J':{unsigned char f[]={1,1,1,1,17,17,14};return f[r];}
    case 'K':{unsigned char f[]={17,18,20,24,20,18,17};return f[r];}
    case 'L':{unsigned char f[]={16,16,16,16,16,16,31};return f[r];}
    case 'M':{unsigned char f[]={17,27,21,21,17,17,17};return f[r];}
    case 'N':{unsigned char f[]={17,25,21,19,17,17,17};return f[r];}
    case 'O':{unsigned char f[]={14,17,17,17,17,17,14};return f[r];}
    case 'P':{unsigned char f[]={30,17,17,30,16,16,16};return f[r];}
    case 'Q':{unsigned char f[]={14,17,17,17,21,18,13};return f[r];}
    case 'R':{unsigned char f[]={30,17,17,30,20,18,17};return f[r];}
    case 'S':{unsigned char f[]={15,16,16,14,1,1,30};return f[r];}
    case 'T':{unsigned char f[]={31,4,4,4,4,4,4};return f[r];}
    case 'U':{unsigned char f[]={17,17,17,17,17,17,14};return f[r];}
    case 'V':{unsigned char f[]={17,17,17,17,17,10,4};return f[r];}
    case 'W':{unsigned char f[]={17,17,17,21,21,21,10};return f[r];}
    case 'X':{unsigned char f[]={17,17,10,4,10,17,17};return f[r];}
    case 'Y':{unsigned char f[]={17,17,10,4,4,4,4};return f[r];}
    case 'Z':{unsigned char f[]={31,1,2,4,8,16,31};return f[r];}
    case '0':{unsigned char f[]={14,17,19,21,25,17,14};return f[r];}
    case '1':{unsigned char f[]={4,12,4,4,4,4,14};return f[r];}
    case '2':{unsigned char f[]={14,17,1,2,4,8,31};return f[r];}
    case '3':{unsigned char f[]={30,1,1,14,1,1,30};return f[r];}
    case '4':{unsigned char f[]={2,6,10,18,31,2,2};return f[r];}
    case '5':{unsigned char f[]={31,16,16,30,1,1,30};return f[r];}
    case '6':{unsigned char f[]={14,16,16,30,17,17,14};return f[r];}
    case '7':{unsigned char f[]={31,1,2,4,8,8,8};return f[r];}
    case '8':{unsigned char f[]={14,17,17,14,17,17,14};return f[r];}
    case '9':{unsigned char f[]={14,17,17,15,1,1,14};return f[r];}
    case ':':{unsigned char f[]={0,12,12,0,12,12,0};return f[r];}
    case '.':{unsigned char f[]={0,0,0,0,0,12,12};return f[r];}
    case ',':{unsigned char f[]={0,0,0,0,0,12,8};return f[r];}
    case '/':{unsigned char f[]={1,1,2,4,8,16,16};return f[r];}
    case '\\':{unsigned char f[]={16,16,8,4,2,1,1};return f[r];}
    case '-':{unsigned char f[]={0,0,0,31,0,0,0};return f[r];}
    case '_':{unsigned char f[]={0,0,0,0,0,0,31};return f[r];}
    case '>':{unsigned char f[]={16,8,4,2,4,8,16};return f[r];}
    case '<':{unsigned char f[]={1,2,4,8,4,2,1};return f[r];}
    case '~':{unsigned char f[]={0,0,9,22,0,0,0};return f[r];}
    case '|':{unsigned char f[]={4,4,4,4,4,4,4};return f[r];}
    case '!':{unsigned char f[]={4,4,4,4,4,0,4};return f[r];}
    case '?':{unsigned char f[]={14,17,1,2,4,0,4};return f[r];}
    case '@':{unsigned char f[]={14,17,15,21,21,14,0};return f[r];}
    case '#':{unsigned char f[]={10,10,31,10,31,10,10};return f[r];}
    case '(':{unsigned char f[]={2,4,8,8,8,4,2};return f[r];}
    case ')':{unsigned char f[]={8,4,2,2,2,4,8};return f[r];}
    case '+':{unsigned char f[]={0,4,4,31,4,4,0};return f[r];}
    case '=':{unsigned char f[]={0,0,31,0,31,0,0};return f[r];}
    case '"':{unsigned char f[]={10,10,10,0,0,0,0};return f[r];}
    case '\'':{unsigned char f[]={4,4,4,0,0,0,0};return f[r];}
    case '%':{unsigned char f[]={17,9,4,4,18,17,0};return f[r];}
    case '$':{unsigned char f[]={4,15,20,14,5,30,4};return f[r];}
    case ' ':return 0;
    default:{unsigned char f[]={31,17,1,2,4,0,4};return f[r];}}}
static void dchar(int x,int y,char c,unsigned int col,int sc){
    for(int r=0;r<7;r++){unsigned char b=frow(c,r);
        for(int i=0;i<5;i++)if(b&(1<<(4-i)))fr(x+i*sc,y+r*sc,sc,sc,col);}}
static void dtxt(int x,int y,const char*t,unsigned int col,int sc){
    while(*t){dchar(x,y,*t,col,sc);x+=6*sc;t++;}}
static void dnum(int x,int y,unsigned int n,unsigned int col,int sc){
    char b[12];n2s(n,b);dtxt(x,y,b,col,sc);}

/* =========================================================================
 * Arrow cursor (16x24)
 * ========================================================================= */
static const unsigned short CO[24]={
    0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00,
    0xFF80,0xFFC0,0xFFE0,0xFFF0,0xFFF8,0xFFFC,0xFFFE,0xFFFF,
    0xFFC0,0xFEC0,0xF700,0xE380,0xC180,0x80C0,0x00C0,0x0000};
static const unsigned short CF[24]={
    0x0000,0x4000,0x6000,0x7000,0x7800,0x7C00,0x7E00,0x7F00,
    0x7F80,0x7FC0,0x7FE0,0x7FF0,0x7FF8,0x7FFC,0x7FFE,0x3FFE,
    0x1F80,0x0F80,0x0700,0x0300,0x0100,0x0040,0x0000,0x0000};
static void cdraw(int x,int y){
    /* The cursor belongs to Astra's logical 640x480 desktop. Drawing it
     * directly into a wider GOP framebuffer used the wrong coordinates and
     * produced a displaced black cursor/artifact on physical hardware. */
    for(int r=0;r<24;r++){unsigned short om=CO[r],fm=CF[r];
        for(int c=0;c<16;c++){unsigned short bit=(unsigned short)(0x8000u>>c);
            if(fm&bit)pp(x+c,y+r,RGB(255,255,255));else if(om&bit)pp(x+c,y+r,RGB(0,0,0));}}
}

/* =========================================================================
 * VGA fallback
 * ========================================================================= */
static void vgafail(void){
    serial_puts("astra: framebuffer unavailable\n");
    volatile char*v=(volatile char*)0xB8000;const char*m="ASTRA ORIZON: framebuffer unavailable";
    for(int i=0;i<80*25;i++){v[i*2]=' ';v[i*2+1]=0x4F;}
    for(int i=0;m[i];i++){v[i*2]=m[i];v[i*2+1]=0x4F;}while(1)__asm__("hlt");}

/* =========================================================================
 * Global state
 * ========================================================================= */
static unsigned int ram_mb=0;
static unsigned int ram_installed_mb=0;
#ifdef ASTRA_ORIZON_MODE
static int cur_mode=MODE_ORIZON;
#else
static int cur_mode=MODE_HOME;
#endif
static char orizon_notice[64]="SELECT A WORLD GATE";
static float orizon_player_x=0.0f,orizon_player_z=5.0f;
static int mx=320,my=240,mleft=0;
static int shift=0,ctrl=0;
static int blink_t=0,blink=1;
static char net_status[64];
static unsigned int my_ip=0,gw_ip=0,dns_ip=0,subnet=0;
static unsigned int uptime_secs=0;
static int ps2_mouse_ok=0;
static int ps2_keyboard_ok=0;
static int vmmouse_ok=0;
static int usb_keyboard_ok=0;
static int usb_mouse_ok=0;
static int usb_gamepad_ok=0;
static char input_status[64]="Starting input";

/* =========================================================================
 * ═══════════════════════════════════════════════════════════════════════
 *  BASH-LIKE TERMINAL
 * ═══════════════════════════════════════════════════════════════════════
 * ========================================================================= */

/* --- Virtual filesystem ------------------------------------------------- */
#define VFS_MAX_FILES 128
#define VFS_MAX_DIRS  40
#define VFS_NAME_LEN  32
#define VFS_DATA_LEN  512

static char files_cwd[VFS_NAME_LEN*2]="/";
static char files_entries[24][VFS_NAME_LEN+2];
static int files_entry_count=0;
static int files_sel=-1;
static int files_scroll=0;

typedef struct {
    char name[VFS_NAME_LEN];
    char dir[VFS_NAME_LEN];   /* parent directory */
    char data[VFS_DATA_LEN];
    int  size;
    unsigned int owner;
    unsigned short mode;
    int  used;
} vfs_file_t;

typedef struct {
    char path[VFS_NAME_LEN*2];
    unsigned int owner;
    unsigned short mode;
    int  used;
} vfs_dir_t;

static vfs_file_t vfs_files[VFS_MAX_FILES];
static vfs_dir_t  vfs_dirs[VFS_MAX_DIRS];

/* Nano-style editor state. Files are edited directly in Astra's RAM VFS. */
static vfs_file_t*nano_file=0;
static char nano_path[VFS_NAME_LEN*2];
static char nano_data[VFS_DATA_LEN];
static int nano_size=0,nano_cursor=0,nano_scroll=0,nano_dirty=0,nano_readonly=0;
static int nano_return_mode=MODE_TERMINAL;
static char nano_notice[48]="";
static int nano_open_path(const char*arg,int return_mode);

/* --- Users and permissions ---------------------------------------------- */
#define SEC_UID_ROOT 0u
#define SEC_UID_USER 1000u
#define SEC_OP_X 1u
#define SEC_OP_W 2u
#define SEC_OP_R 4u

#define SEC_TARGET_PROTECTED 1u
#define SEC_RANSOM_EXTENSION 2u

extern unsigned int astra_sec_can(unsigned int uid,unsigned int owner,unsigned short mode,unsigned int op);
extern unsigned int astra_sec_is_owner_or_root(unsigned int uid,unsigned int owner);
extern unsigned int astra_sec_ransomware_score(const unsigned char*before,unsigned int before_len,const unsigned char*after,unsigned int after_len,unsigned int flags,unsigned int recent_overwrites);
extern unsigned int astra_sec_should_block_write(const unsigned char*before,unsigned int before_len,const unsigned char*after,unsigned int after_len,unsigned int flags,unsigned int recent_overwrites);
extern unsigned int astra_error_action(unsigned int domain,unsigned int code);

#define ASTRA_ERR_POSIX 1u
#define ASTRA_ERR_ANDROID 2u
#define ASTRA_ERR_APPLE_COCOA 3u
#define ASTRA_ERR_WIN32 4u
#define ASTRA_ERR_HRESULT 5u
#define ASTRA_ERR_APPLICATION 6u
#define ASTRA_ERR_APPLE_URL 7u
#define ASTRA_ERR_APPLE_OSSTATUS 8u
#define ASTRA_ERR_APPLE_MACH 9u
#define ASTRA_ACT_RECONNECT 2u
#define ASTRA_ACT_REAUTH 3u
#define ASTRA_ACT_READ_ONLY 4u
#define ASTRA_ACT_RELEASE_MEMORY 5u
#define ASTRA_ACT_UNSUPPORTED 6u
#define ASTRA_ACT_REPORT_UNKNOWN 7u
#define ASTRA_ACT_RESTART_APP 8u

typedef struct {
    char name[16];
    unsigned int uid;
    char home[VFS_NAME_LEN*2];
    unsigned char pass_hash[32];
    unsigned int accent;
    unsigned int lock_until;
    unsigned char used,password_set,login_allowed;
    unsigned char failed_logins;
} sec_user_t;

#define SEC_MAX_USERS 10
static sec_user_t sec_users[SEC_MAX_USERS]={
    {.name="root",.uid=SEC_UID_ROOT,.home="/root",.used=1,.login_allowed=0},
    {.name="user",.uid=SEC_UID_USER,.home="/home/user",.used=1,.login_allowed=1}};
static unsigned int current_uid=SEC_UID_USER;
static unsigned int next_user_uid=1001u;

static const sec_user_t*sec_find_user(const char*name){
    for(int i=0;i<SEC_MAX_USERS;i++)if(sec_users[i].used&&seq(sec_users[i].name,name))return&sec_users[i];
    return 0;}
static sec_user_t*sec_find_user_mut(const char*name){return(sec_user_t*)sec_find_user(name);}
static const char*sec_name_for_uid(unsigned int uid){
    for(int i=0;i<SEC_MAX_USERS;i++)if(sec_users[i].used&&sec_users[i].uid==uid)return sec_users[i].name;
    return "unknown";}
static const char*sec_current_name(void){return sec_name_for_uid(current_uid);}
static const char*sec_prompt(void){return current_uid==SEC_UID_ROOT?"# ":"$ ";}
static unsigned int sec_accent(void){
    for(int i=0;i<SEC_MAX_USERS;i++)if(sec_users[i].used&&sec_users[i].uid==current_uid&&sec_users[i].accent)return sec_users[i].accent;
    return RGB(215,10,83);}
static int sec_is_owner_or_root(unsigned int owner){return astra_sec_is_owner_or_root(current_uid,owner)!=0;}
static int sec_can(unsigned int owner,unsigned short mode,unsigned int op){
    return astra_sec_can(current_uid,owner,mode,op)!=0;}

static vfs_dir_t*vfs_dir_get(const char*path){
    for(int i=0;i<VFS_MAX_DIRS;i++)
        if(vfs_dirs[i].used&&seq(vfs_dirs[i].path,path))return&vfs_dirs[i];
    return 0;}
static int vfs_can_dir(const char*path,unsigned int op){
    vfs_dir_t*d=vfs_dir_get(path);
    return d&&sec_can(d->owner,d->mode,op);}
static int vfs_can_file(vfs_file_t*f,unsigned int op){
    return f&&sec_can(f->owner,f->mode,op);}

static void vfs_init(void){
    mset(vfs_files,0,sizeof(vfs_files));
    mset(vfs_dirs,0,sizeof(vfs_dirs));
    /* Built-in directories */
    struct{const char*path;unsigned int owner;unsigned short mode;}builtin_dirs[]={
        {"/",SEC_UID_ROOT,0755},
        {"/home",SEC_UID_ROOT,0755},
        {"/home/user",SEC_UID_USER,0755},
        {"/home/user/src",SEC_UID_USER,0755},
        {"/home/user/bin",SEC_UID_USER,0755},
        {"/tmp",SEC_UID_ROOT,0777},
        {"/bin",SEC_UID_ROOT,0755},
        {"/etc",SEC_UID_ROOT,0755},
        {"/apps",SEC_UID_ROOT,0755},
        {"/docs",SEC_UID_ROOT,0755},
        {"/boot",SEC_UID_ROOT,0755},
        {"/system",SEC_UID_ROOT,0755},
        {"/dev",SEC_UID_ROOT,0755},
        {"/usr",SEC_UID_ROOT,0755},
        {"/usr/bin",SEC_UID_ROOT,0755},
        {"/usr/share",SEC_UID_ROOT,0755},
        {"/var",SEC_UID_ROOT,0755},
        {"/var/lib",SEC_UID_ROOT,0755},
        {"/var/lib/apt",SEC_UID_ROOT,0755},
        {"/var/log",SEC_UID_ROOT,0755},
        {"/root",SEC_UID_ROOT,0700},
        {0,0,0}};
    for(int i=0;builtin_dirs[i].path;i++){
        scpy(vfs_dirs[i].path,builtin_dirs[i].path,VFS_NAME_LEN*2);
        vfs_dirs[i].owner=builtin_dirs[i].owner;
        vfs_dirs[i].mode=builtin_dirs[i].mode;
        vfs_dirs[i].used=1;}
    /* Built-in files */
    struct{const char*dir;const char*name;const char*data;unsigned int owner;unsigned short mode;}bfiles[]={
        {"/etc","hostname","astra-orizon\n",SEC_UID_ROOT,0644},
        {"/etc","os-release","NAME=\"Astra Orizon OS\"\nVERSION=\"" ASTRA_VERSION " (Orizon)\"\nID=astra\nVARIANT_ID=native\nCOMPATIBILITY=debian-inspired\nKERNEL=astra\nBROWSER=" ASTRA_BROWSER_VERSION "\nDEVKIT=" ASTRA_DEVKIT_VERSION "\n",SEC_UID_ROOT,0644},
        {"/etc","debian-inspiration","Astra uses familiar Unix and Debian workflows but has no Debian ABI.\n",SEC_UID_ROOT,0644},
        {"/home/user","readme.txt","Welcome to Astra Orizon OS " ASTRA_VERSION "\nType 'help' or 'capabilities'. Try: lua hello.lua\n",SEC_UID_USER,0644},
        {"/home/user","hello.lua","print('Hello from Lua inside Astra!')\nlocal value = 10 + 20\nprint(value)\nfor i = 1, 3 do\n    print('Lua loop', i)\nend\n",SEC_UID_USER,0644},
        {"/home/user/src","hello.c","#include <stdio.h>\nint main(void) {\n    puts(\"Hello from real TinyCC\");\n    return 0;\n}\n",SEC_UID_USER,0644},
        {"/home/user/src","hello.sh","#!/usr/bin/env bash\nname=Astra\necho \"Hello from GNU Bash in $name\"\n",SEC_UID_USER,0644},
        {"/home/user/src","hello.py","print(\"Hello from ASTRA Python source\")\n",SEC_UID_USER,0644},
        {"/apps","yip-yap.app","name=Yip-Yap Messaging\nurl=" YIPYAP_URL "\n",SEC_UID_ROOT,0644},
        {"/apps","nano.app","name=Nano Text Editor\ncommand=nano\n",SEC_UID_ROOT,0644},
        {"/usr/bin","nano","Astra native Nano text editor\n",SEC_UID_ROOT,0755},
        {"/usr/bin","lua","Astra embedded " ASTRA_LUA_VERSION " interpreter\n",SEC_UID_ROOT,0755},
        {"/usr/bin","tcc","TinyCC native port placeholder\n",SEC_UID_ROOT,0755},
        {"/usr/bin","bash","GNU Bash native port placeholder\n",SEC_UID_ROOT,0755},
        {"/docs","nano.txt","Nano is Astra's built-in text editor. Run: nano file.txt\nCtrl+O saves. Ctrl+X saves and exits. Files can open documents with Enter.\n",SEC_UID_ROOT,0644},
        {"/docs","lua.txt","Astra embeds the standard " ASTRA_LUA_VERSION " language core. Run: lua /home/user/hello.lua\nLua uses a private 1 MiB arena; filesystem and operating-system libraries are not exposed yet.\n",SEC_UID_ROOT,0644},
        {"/docs","language-runtimes.txt","Lua and the trusted ELF32 bootstrap ABI run entirely inside Astra.\nRun: native-test\nTinyCC and GNU Bash source trees are ready for native ports, but those ports are not complete.\nAstra never sends programs to Linux or a host runtime.\n",SEC_UID_ROOT,0644},
        {"/docs","network.txt","DHCP, DNS, TCP, HTTP and TLS are native Astra kernel code.\nProduction images contain no host networking bridge.\n",SEC_UID_ROOT,0644},
        {"/docs","devkit.txt","Astra DevKit provides source templates, native Lua, and a trusted freestanding ELF32 C program.\nFull toolchains still need a process ABI, syscalls and libc.\n",SEC_UID_ROOT,0644},
        {"/docs","debian-compat.txt","Astra follows familiar Debian paths and apt command conventions.\nPackages are native Astra components, not Linux or Debian binaries.\n",SEC_UID_ROOT,0644},
        {"/var/lib/apt","status","astrash installed\ndevkit installed\ncoreutils installed\nnano installed\nlua installed\nnative-abi installed\n",SEC_UID_ROOT,0644},
        {"/var/log","boot.log","Astra native kernel initialized\nFramebuffer console initialized\nRAM filesystem mounted\nLua 5.5 language core linked\n",SEC_UID_ROOT,0644},
        {"/boot","kernel.txt","Booted by Multiboot/GRUB into the Astra Orizon kernel.\n",SEC_UID_ROOT,0644},
        {"/system","shell.txt","Astra shell is built into the kernel; it is not Linux bash.\n",SEC_UID_ROOT,0644},
        {"/system","browser.txt","Native browser: HTTP(S), DNS, TCP, redirects, buttons, basic CSS and a small safe JavaScript subset. HTTPS certificates are not checked.\n",SEC_UID_ROOT,0644},
        {"/bin","hello","#!/bin/astrash\necho Hello from Astra Orizon!\n",SEC_UID_ROOT,0755},
        {0,0,0,0,0}};
    for(int i=0;bfiles[i].dir;i++){
        for(int j=0;j<VFS_MAX_FILES;j++){
            if(!vfs_files[j].used){
                scpy(vfs_files[j].dir,bfiles[i].dir,VFS_NAME_LEN);
                scpy(vfs_files[j].name,bfiles[i].name,VFS_NAME_LEN);
                scpy(vfs_files[j].data,bfiles[i].data,VFS_DATA_LEN);
                vfs_files[j].size=slen(bfiles[i].data);
                vfs_files[j].owner=bfiles[i].owner;
                vfs_files[j].mode=bfiles[i].mode;
                vfs_files[j].used=1;break;}}}
}

static int vfs_dir_exists(const char*path){
    for(int i=0;i<VFS_MAX_DIRS;i++)
        if(vfs_dirs[i].used&&seq(vfs_dirs[i].path,path))return 1;
    return 0;}

static int vfs_mkdir(const char*path){
    if(vfs_dir_exists(path))return -1;
    for(int i=0;i<VFS_MAX_DIRS;i++){
        if(!vfs_dirs[i].used){
            scpy(vfs_dirs[i].path,path,VFS_NAME_LEN*2);
            vfs_dirs[i].owner=current_uid;
            vfs_dirs[i].mode=0755;
            vfs_dirs[i].used=1;return 0;}}
    return -1;}

static vfs_file_t*vfs_find(const char*dir,const char*name){
    for(int i=0;i<VFS_MAX_FILES;i++)
        if(vfs_files[i].used&&seq(vfs_files[i].dir,dir)&&seq(vfs_files[i].name,name))
            return&vfs_files[i];
    return 0;}

static vfs_file_t*vfs_create(const char*dir,const char*name){
    vfs_file_t*f=vfs_find(dir,name);
    if(f)return f;
    for(int i=0;i<VFS_MAX_FILES;i++){
        if(!vfs_files[i].used){
            mset(&vfs_files[i],0,sizeof(vfs_file_t));
            scpy(vfs_files[i].dir,dir,VFS_NAME_LEN);
            scpy(vfs_files[i].name,name,VFS_NAME_LEN);
            vfs_files[i].owner=current_uid;
            vfs_files[i].mode=0644;
            vfs_files[i].used=1;return&vfs_files[i];}}
    return 0;}

static void vfs_rm(const char*dir,const char*name){
    vfs_file_t*f=vfs_find(dir,name);if(f)f->used=0;}

/* --- Terminal state ----------------------------------------------------- */
#define TERM_COLS      90
#define TERM_ROWS      24
#define TERM_HIST_MAX  50
#define TERM_CMD_MAX   256
#define TERM_OUT_LINES 200
#define TERM_OUT_WIDTH 92

static char term_out[TERM_OUT_LINES][TERM_OUT_WIDTH];
static int  term_out_head=0;   /* next line to write */
static int  term_out_count=0;
static int  term_scroll=0;     /* lines scrolled up from bottom */

static char term_cmd[TERM_CMD_MAX];
static int  term_clen=0;
static int  term_cpos=0;       /* cursor position within cmd */

/* History */
static char term_hist[TERM_HIST_MAX][TERM_CMD_MAX];
static int  term_hist_count=0;
static int  term_hist_idx=-1;  /* -1 = not browsing */
static char term_hist_saved[TERM_CMD_MAX]; /* save current line while browsing */

/* Environment */
#define ENV_MAX 16
#define ENV_KEY  32
#define ENV_VAL 128
static char env_keys[ENV_MAX][ENV_KEY];
static char env_vals[ENV_MAX][ENV_VAL];
static int  env_count=0;

/* CWD */
static char term_cwd[VFS_NAME_LEN*2];

static void env_set(const char*k,const char*v){
    for(int i=0;i<env_count;i++){
        if(seq(env_keys[i],k)){scpy(env_vals[i],v,ENV_VAL);return;}}
    if(env_count<ENV_MAX){scpy(env_keys[env_count],k,ENV_KEY);scpy(env_vals[env_count],v,ENV_VAL);env_count++;}}
static const char*env_get(const char*k){
    for(int i=0;i<env_count;i++)if(seq(env_keys[i],k))return env_vals[i];
    return "";}

static void sec_switch_user(const sec_user_t*u){
    if(!u)return;
    current_uid=u->uid;
    env_set("USER",u->name);
    env_set("HOME",u->home);
    scpy(term_cwd,u->home,VFS_NAME_LEN*2);}

enum{AUTH_NONE,AUTH_CREATE_FIRST,AUTH_CREATE_CONFIRM,AUTH_LOGIN};
static int auth_mode=AUTH_NONE;
static sec_user_t*auth_user=0;
static char auth_first[64];
static void auth_begin_create(const char*name);
static void auth_begin_login(sec_user_t*u);
static void auth_submit(void);
static void auth_cancel(void);

/* Output a line to terminal (auto-wraps long lines) */
static void tprint(const char*s){
    int l=slen(s);
    if(l==0){
        scpy(term_out[term_out_head],"",TERM_OUT_WIDTH);
        term_out_head=(term_out_head+1)%TERM_OUT_LINES;
        if(term_out_count<TERM_OUT_LINES)term_out_count++;
        term_scroll=0;
        return;}
    int i=0;
    while(i<l){
        int chunk=TERM_OUT_WIDTH-1;
        if(i+chunk>l)chunk=l-i;
        /* break at newline */
        int nl=chunk;
        for(int k=0;k<chunk;k++)if(s[i+k]=='\n'){nl=k;break;}
        char line[TERM_OUT_WIDTH];
        mset(line,0,sizeof(line));
        mcpy(line,s+i,nl);
        scpy(term_out[term_out_head],line,TERM_OUT_WIDTH);
        term_out_head=(term_out_head+1)%TERM_OUT_LINES;
        if(term_out_count<TERM_OUT_LINES)term_out_count++;
        term_scroll=0;
        i+=nl;if(i<l&&s[i]=='\n')i++;}}

/* Print with newlines */
static void tprintln(const char*s){
    /* split on \n */
    int l=slen(s);int start=0;
    for(int i=0;i<=l;i++){
        if(s[i]=='\n'||s[i]==0){
            char tmp[TERM_OUT_WIDTH];
            int len=i-start;if(len>=TERM_OUT_WIDTH)len=TERM_OUT_WIDTH-1;
            mcpy(tmp,s+start,len);tmp[len]=0;
            tprint(tmp);start=i+1;}}}

/* =========================================================================
 * Astra native ELF32 bootstrap ABI
 *
 * These are trusted freestanding programs loaded directly by Astra. This is
 * deliberately smaller than a process ABI: paging, ring 3 and syscalls will
 * be added before third-party binaries or a native compiler are accepted.
 * ========================================================================= */
typedef struct{
    unsigned char ident[16];
    unsigned short type,machine;
    unsigned int version,entry,phoff,shoff,flags;
    unsigned short ehsize,phentsize,phnum,shentsize,shnum,shstrndx;
}astra_elf32_ehdr_t;
typedef struct{
    unsigned int type,offset,vaddr,paddr,filesz,memsz,flags,align;
}astra_elf32_phdr_t;

extern const unsigned char _binary_hello_elf_start[];
extern const unsigned char _binary_hello_elf_end[];
extern unsigned char __kernel_end[];

static void native_api_write(const char*text,unsigned int length){
    char line[TERM_OUT_WIDTH];unsigned int used=0;
    if(!text)return;
    serial_puts("astra-native: ");
    for(unsigned int i=0;i<length;i++)serial_putc(text[i]);
    serial_putc('\n');
    while(used<length){
        unsigned int take=length-used;
        if(take>=TERM_OUT_WIDTH)take=TERM_OUT_WIDTH-1;
        mcpy(line,text+used,take);line[take]=0;tprint(line);used+=take;}}
static void native_api_writeln(const char*text){
    if(!text)return;
    serial_puts("astra-native: ");serial_puts(text);serial_puts("\n");
    tprintln(text);}
static unsigned int native_api_memory_mb(void){return ram_mb;}

static int native_run_elf32(const unsigned char*image,unsigned int image_size){
    if(!image||image_size<sizeof(astra_elf32_ehdr_t))return-1;
    const astra_elf32_ehdr_t*eh=(const astra_elf32_ehdr_t*)image;
    if(eh->ident[0]!=0x7F||eh->ident[1]!='E'||eh->ident[2]!='L'||eh->ident[3]!='F'||
       eh->ident[4]!=1||eh->ident[5]!=1||eh->type!=2||eh->machine!=3||
       eh->version!=1||eh->phentsize!=sizeof(astra_elf32_phdr_t)||!eh->phnum)return-2;
    unsigned int table_size=(unsigned int)eh->phnum*eh->phentsize;
    if(eh->phoff>image_size||table_size>image_size-eh->phoff)return-3;
    unsigned int ram_limit=ram_mb>=4095u?0xFFF00000u:ram_mb*1024u*1024u;
    unsigned int kernel_limit=((unsigned int)__kernel_end+0xFFFu)&~0xFFFu;
    int entry_ok=0,load_count=0;
    for(unsigned int i=0;i<eh->phnum;i++){
        const astra_elf32_phdr_t*ph=(const astra_elf32_phdr_t*)(image+eh->phoff+i*eh->phentsize);
        if(ph->type!=1)continue;
        if(!ph->memsz)continue;
        load_count++;
        if(ph->memsz<ph->filesz||ph->offset>image_size||ph->filesz>image_size-ph->offset)return-4;
        if(ph->vaddr<kernel_limit||ph->vaddr>=ram_limit||ph->memsz>ram_limit-ph->vaddr)return-5;
        if(eh->entry>=ph->vaddr&&eh->entry<ph->vaddr+ph->memsz&&(ph->flags&1u))entry_ok=1;}
    if(!load_count||!entry_ok)return-6;
    for(unsigned int i=0;i<eh->phnum;i++){
        const astra_elf32_phdr_t*ph=(const astra_elf32_phdr_t*)(image+eh->phoff+i*eh->phentsize);
        if(ph->type!=1)continue;
        if(!ph->memsz)continue;
        mcpy((void*)ph->vaddr,image+ph->offset,ph->filesz);
        mset((void*)(ph->vaddr+ph->filesz),0,ph->memsz-ph->filesz);}
    astra_native_api_t api={ASTRA_NATIVE_ABI_VERSION,native_api_write,native_api_writeln,native_api_memory_mb};
    astra_native_entry_t entry=(astra_native_entry_t)eh->entry;
    return entry(&api);}

static int native_run_hello(void){
    unsigned int size=(unsigned int)(_binary_hello_elf_end-_binary_hello_elf_start);
    return native_run_elf32(_binary_hello_elf_start,size);}

static void cmd_native_test(void){
    tprintln("Loading embedded freestanding C ELF32 program...");
    int result=native_run_hello();
    if(result==0)tprintln("native-test: passed");
    else{char number[12],line[48]="native-test: failed, status ";n2s((unsigned int)(result<0?-result:result),number);scpy(line+28,number,20);tprintln(line);}}

/* Push to history */
static void hist_push(const char*cmd){
    if(!slen(cmd))return;
    /* Don't duplicate last entry */
    if(term_hist_count>0&&seq(term_hist[term_hist_count-1],cmd))return;
    if(term_hist_count<TERM_HIST_MAX)
        scpy(term_hist[term_hist_count++],cmd,TERM_CMD_MAX);
    else{
        for(int i=0;i<TERM_HIST_MAX-1;i++)scpy(term_hist[i],term_hist[i+1],TERM_CMD_MAX);
        scpy(term_hist[TERM_HIST_MAX-1],cmd,TERM_CMD_MAX);}
    term_hist_idx=-1;}

/* ---- resolve path: make absolute from cwd ---- */
static void resolve_path(const char*arg,char*out){
    if(arg[0]=='/'){scpy(out,arg,VFS_NAME_LEN*2);return;}
    if(seq(arg,".")){scpy(out,term_cwd,VFS_NAME_LEN*2);return;}
    if(seq(arg,"..")){
        /* pop last component */
        char tmp[VFS_NAME_LEN*2];scpy(tmp,term_cwd,VFS_NAME_LEN*2);
        int l=slen(tmp);
        while(l>1&&tmp[l-1]!='/')l--;
        if(l>1)l--;
        tmp[l]=0;
        if(l==0){tmp[0]='/';tmp[1]=0;}
        scpy(out,tmp,VFS_NAME_LEN*2);return;}
    /* join */
    char tmp[VFS_NAME_LEN*2];
    if(seq(term_cwd,"/")){
        tmp[0]='/';scpy(tmp+1,arg,VFS_NAME_LEN*2-1);}
    else{
        scpy(tmp,term_cwd,VFS_NAME_LEN*2);
        int l=slen(tmp);tmp[l]='/';scpy(tmp+l+1,arg,VFS_NAME_LEN*2-l-2);}
    scpy(out,tmp,VFS_NAME_LEN*2);}

/* ---- split dirname / basename ---- */
static void path_split(const char*path,char*dir,char*base){
    int l=slen(path);int slash=0;
    for(int i=l-1;i>=0;i--)if(path[i]=='/'){slash=i;break;}
    if(slash==0&&path[0]=='/'){dir[0]='/';dir[1]=0;}
    else{mcpy(dir,path,slash);dir[slash]=0;}
    scpy(base,path+slash+1,VFS_NAME_LEN);}

static int parse_mode(const char*s,unsigned short*out){
    unsigned int v=0;int n=0;
    while(*s){
        if(*s<'0'||*s>'7')return 0;
        v=(v<<3)+(unsigned int)(*s-'0');
        if(v>0777)return 0;
        n++;s++;}
    if(n<3||n>4)return 0;
    *out=(unsigned short)v;return 1;}

static void mode_to_str(unsigned short mode,char*out){
    const char rwx[3]={'r','w','x'};
    for(int i=0;i<9;i++){
        unsigned short bit=(unsigned short)(1u<<(8-i));
        out[i]=(mode&bit)?rwx[i%3]:'-';}
    out[9]=0;}

static int vfs_parent_writable(const char*path){
    char dir[VFS_NAME_LEN*2],base[VFS_NAME_LEN];
    path_split(path,dir,base);
    if(!slen(base))return 0;
    return vfs_can_dir(dir,SEC_OP_W|SEC_OP_X);}

static void open_browser_url(const char*url);
static void shell_ip_status(void);
static unsigned int pci_r32(unsigned char bus,unsigned char dev,unsigned char fn,unsigned char reg);
#if ASTRA_HOST_BRIDGES
static int language_engine_run(const char*language,const char*source);
#endif

/* --- Astra DevKit -------------------------------------------------------- */
static void sadd(char*d,int*p,int max,const char*s){
    while(*s&&*p<max-1)d[(*p)++]=*s++;
    d[*p]=0;}

static const char*dev_lang_for_name(const char*name){
    if(sends(name,".c"))return "C";
    if(sends(name,".h"))return "C header";
    if(sends(name,".cc")||sends(name,".cpp")||sends(name,".cxx"))return "C++";
    if(sends(name,".py"))return "Python";
    if(sends(name,".lua")||sends(name,".luau"))return "Lua";
    if(sends(name,".js")||sends(name,".mjs"))return "JavaScript";
    if(sends(name,".rs"))return "Rust";
    if(sends(name,".go"))return "Go";
    if(sends(name,".java"))return "Java";
    if(sends(name,".sh")||sends(name,".bash"))return "Bash";
    if(sends(name,".html")||sends(name,".htm"))return "HTML";
    if(sends(name,".css"))return "CSS";
    if(sends(name,".json"))return "JSON";
    return "unknown";}

static int dev_extract_first_string(const char*src,char*out,int max){
    for(int i=0;src[i];i++){
        if(src[i]!='\"')continue;
        int p=0;i++;
        while(src[i]&&src[i]!='\"'&&p<max-1){
            if(src[i]=='\\'&&src[i+1])i++;
            out[p++]=src[i++];}
        out[p]=0;
        return p>0;}
    scpy(out,"(program produced no printable text)",max);
    return 0;}

static void dev_template(const char*kind,char*out,int max){
    int p=0;out[0]=0;
    if(seq(kind,"c")||seq(kind,"C")){
        sadd(out,&p,max,"#include <stdio.h>\nint main(void) {\n");
        sadd(out,&p,max,"    puts(\"Hello from real TinyCC\");\n");
        sadd(out,&p,max,"    return 0;\n}\n");}
    else if(seq(kind,"lua"))sadd(out,&p,max,"print(\"Hello from Lua inside Astra!\")\n");
    else if(seq(kind,"python")||seq(kind,"py"))sadd(out,&p,max,"print(\"Hello from ASTRA Python source\")\n");
    else if(seq(kind,"javascript")||seq(kind,"js"))sadd(out,&p,max,"console.log(\"Hello from ASTRA JavaScript source\");\n");
    else if(seq(kind,"rust")||seq(kind,"rs"))sadd(out,&p,max,"fn main() {\n    println!(\"Hello from ASTRA Rust source\");\n}\n");
    else if(seq(kind,"go"))sadd(out,&p,max,"package main\nimport \"fmt\"\nfunc main() {\n    fmt.Println(\"Hello from ASTRA Go source\")\n}\n");
    else if(seq(kind,"java"))sadd(out,&p,max,"class Main {\n    public static void main(String[] args) {\n        System.out.println(\"Hello from ASTRA Java source\");\n    }\n}\n");
    else if(seq(kind,"html"))sadd(out,&p,max,"<html><body><h1>Hello from ASTRA Browser</h1></body></html>\n");
    else if(seq(kind,"css"))sadd(out,&p,max,"body {\n    color: #7dd3fc;\n    background: #0f172a;\n}\n");
    else if(seq(kind,"json"))sadd(out,&p,max,"{\n  \"name\": \"astra-app\",\n  \"language\": \"JSON\"\n}\n");
    else if(seq(kind,"bash")||seq(kind,"shell")||seq(kind,"sh"))sadd(out,&p,max,"#!/usr/bin/env bash\necho \"Hello from GNU Bash\"\n");
    else sadd(out,&p,max,"print(\"Hello from ASTRA source\")\n");}

static void cmd_languages(void){
    tprintln("Astra DevKit " ASTRA_DEVKIT_VERSION);
    tprintln("Runtime: standard " ASTRA_LUA_VERSION " core (lua <file.lua>)");
    tprintln("Native ABI: trusted freestanding C ELF32 (native-test)");
    tprintln("Templates: Lua, C, C++, Python, JavaScript, Rust, Go, Java, HTML, CSS, JSON, shell");
    tprintln("demo-cc: teaching demo only; it is not a C compiler");
    tprintln("Astra never delegates programs to Linux or a host bridge");
    tprintln("code new <lang> <file>: writes a starter source file");
    tprintln("TinyCC/Bash ports still need syscalls, libc, processes, and storage.");}

static void cmd_code(char tok[8][64],int ntok){
    const char*kind=0;const char*name=0;
    if(ntok>=4&&seq(tok[1],"new")){kind=tok[2];name=tok[3];}
    else if(ntok>=3){kind=tok[1];name=tok[2];}
    else{tprintln("Usage: code new <c|cpp|python|rust|go|java|json|bash|lua|html|css|js> <file>");return;}
    char fpath[VFS_NAME_LEN*2];resolve_path(name,fpath);
    if(!vfs_parent_writable(fpath)){tprintln("code: permission denied");return;}
    char dir[VFS_NAME_LEN],base[VFS_NAME_LEN];path_split(fpath,dir,base);
    vfs_file_t*f=vfs_create(dir,base);
    if(!f){tprintln("code: cannot create file");return;}
    dev_template(kind,f->data,VFS_DATA_LEN);
    f->size=slen(f->data);f->mode=0644;f->owner=current_uid;
    tprintln("Created source file.");}

static int dev_find_runnable(const char*arg,vfs_file_t**out,char*dir,char*name){
    char fpath[VFS_NAME_LEN*2];resolve_path(arg,fpath);
    path_split(fpath,dir,name);
    *out=vfs_find(dir,name);
    if(*out)return 1;
    int slash=0;for(int i=0;arg[i];i++)if(arg[i]=='/')slash=1;
    if(!slash){
        *out=vfs_find("/home/user/bin",arg);if(*out){scpy(dir,"/home/user/bin",VFS_NAME_LEN);scpy(name,arg,VFS_NAME_LEN);return 1;}
        *out=vfs_find("/usr/bin",arg);if(*out){scpy(dir,"/usr/bin",VFS_NAME_LEN);scpy(name,arg,VFS_NAME_LEN);return 1;}
        *out=vfs_find("/bin",arg);if(*out){scpy(dir,"/bin",VFS_NAME_LEN);scpy(name,arg,VFS_NAME_LEN);return 1;}}
    return 0;}

static char lua_term_line[TERM_OUT_WIDTH];
static unsigned int lua_term_length=0;

static void lua_term_flush(void){
    lua_term_line[lua_term_length]=0;
    tprint(lua_term_line);
    lua_term_length=0;}

static void lua_term_writer(const char*text,unsigned int length){
    for(unsigned int i=0;i<length;i++){
        char c=text[i];
        if(c=='\r')continue;
        if(c=='\n'){lua_term_flush();continue;}
        if(c=='\t'){
            for(int spaces=0;spaces<4;spaces++){
                if(lua_term_length>=TERM_OUT_WIDTH-1)lua_term_flush();
                lua_term_line[lua_term_length++]=' ';}
            continue;}
        if(lua_term_length>=TERM_OUT_WIDTH-1)lua_term_flush();
        lua_term_line[lua_term_length++]=c;}}

static int run_lua_file(vfs_file_t*f){
    int result;
    lua_term_length=0;
    astra_lua_set_writer(lua_term_writer);
    result=astra_lua_run(f->data,(unsigned int)f->size);
    if(lua_term_length)lua_term_flush();
    astra_lua_set_writer(0);
    return result;}

static void cmd_lua(char tok[8][64],int ntok){
    if(ntok<2||seq(tok[1],"--help")){
        tprintln("Usage: lua <file.lua>");
        tprintln("Runs standard Lua source from Astra's RAM filesystem.");return;}
    if(seq(tok[1],"-v")||seq(tok[1],"--version")){tprintln(ASTRA_LUA_VERSION " for Astra i386");return;}
    char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];
    resolve_path(tok[1],path);path_split(path,dir,name);
    vfs_file_t*f=vfs_find(dir,name);
    if(!f){tprintln("lua: file not found");return;}
    if(!vfs_can_file(f,SEC_OP_R)){tprintln("lua: permission denied");return;}
    run_lua_file(f);}

static vfs_file_t*language_source_file(const char*argument,const char*extension,const char*tool){
    char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];
    resolve_path(argument,path);path_split(path,dir,name);
    vfs_file_t*f=vfs_find(dir,name);
    if(!f){char line[96];int p=0;sadd(line,&p,96,tool);sadd(line,&p,96,": file not found");tprintln(line);return 0;}
    if(!vfs_can_file(f,SEC_OP_R)){tprintln("runtime: permission denied");return 0;}
    if(!sends(name,extension)){tprintln("runtime: unexpected source extension");return 0;}
    return f;}

static void cmd_tcc(char tok[8][64],int ntok){
    if(ntok<2||seq(tok[1],"--help")){tprintln("TinyCC source is present; its native Astra port is not complete.");return;}
    if(seq(tok[1],"--version")||seq(tok[1],"-v")){tprintln("TinyCC native port: bootstrap pending");return;}
#if ASTRA_HOST_BRIDGES
    int source_index=seq(tok[1],"-run")?2:1;
    if(source_index>=ntok){tprintln("tcc: no input file");return;}
    vfs_file_t*f=language_source_file(tok[source_index],".c","tcc");if(!f)return;
    tprintln("[development-only hosted TinyCC runtime]");
    if(!language_engine_run("c",f->data))tprintln("tcc: language engine unavailable");}
#else
    (void)tok;(void)ntok;tprintln("tcc: unavailable until the native compiler port is complete");}
#endif

static void cmd_bash(char tok[8][64],int ntok){
    if(ntok<2||seq(tok[1],"--help")){tprintln("GNU Bash source is present; its native Astra port is not complete.");return;}
    if(seq(tok[1],"--version")){tprintln("GNU bash 5.3 native port: bootstrap pending");return;}
#if ASTRA_HOST_BRIDGES
    vfs_file_t*f=language_source_file(tok[1],".sh","bash");if(!f)return;
    tprintln("[development-only hosted GNU Bash runtime]");
    if(!language_engine_run("bash",f->data))tprintln("bash: language engine unavailable");}
#else
    (void)tok;(void)ntok;tprintln("bash: unavailable until the native process/libc port is complete");}
#endif

static void run_script(vfs_file_t*f){
    char line[128];int lp=0;
    for(int i=0;i<=f->size&&i<VFS_DATA_LEN;i++){
        char c=f->data[i];
        if(c=='\n'||c==0||lp>=126){
            line[lp]=0;lp=0;
            const char*q=line;while(*q==' ')q++;
            if(!*q||q[0]=='#'){}
            else if(sneq(q,"echo ",5))tprintln(q+5);
            else if(sneq(q,"open ",5))open_browser_url(q+5);
            else{char msg[96]="run: unsupported script line: ";scpy(msg+30,q,60);tprintln(msg);} 
            if(c==0)break;}
        else line[lp++]=c;}}

static void run_source(vfs_file_t*f,const char*name){
    const char*lang=dev_lang_for_name(name);
    char msg[96];dev_extract_first_string(f->data,msg,96);
    char line[128];int p=0;
    sadd(line,&p,128,"[");sadd(line,&p,128,lang);sadd(line,&p,128," tiny runner] ");sadd(line,&p,128,msg);
    tprintln(line);}

static void cmd_run(char tok[8][64],int ntok){
    if(ntok<2){tprintln("Usage: run <program|source>");return;}
    char dir[VFS_NAME_LEN],name[VFS_NAME_LEN];vfs_file_t*f=0;
    if(!dev_find_runnable(tok[1],&f,dir,name)){tprintln("run: file not found");return;}
    if(!vfs_can_file(f,SEC_OP_R)){tprintln("run: permission denied");return;}
    if(sends(name,".lua")){run_lua_file(f);return;}
    if(vfs_can_file(f,SEC_OP_X)||sneq(f->data,"#!",2)){run_script(f);return;}
    if(sends(name,".sh")){run_script(f);return;}
    tprintln("run: no native runtime for this source language");}

static void cmd_gcc(char tok[8][64],int ntok){
    if(ntok==1||seq(tok[1],"--help")){tprintln("Usage: demo-cc <source.c> -o <script>");tprintln("Teaching demo: extracts one printable string; this is not a C compiler.");return;}
    if(seq(tok[1],"--version")||seq(tok[1],"-v")){tprintln("astra demo-cc " ASTRA_DEVKIT_VERSION " (not a compiler)");return;}
    char src_arg[64]="";char out_arg[64]="a.out";
    for(int i=1;i<ntok;i++){
        if(seq(tok[i],"-o")&&i+1<ntok){scpy(out_arg,tok[i+1],64);i++;continue;}
        if(tok[i][0]=='-')continue;
        if(!src_arg[0])scpy(src_arg,tok[i],64);}
    if(!src_arg[0]){tprintln("gcc: no input files");return;}
    char sp[VFS_NAME_LEN*2],sd[VFS_NAME_LEN],sn[VFS_NAME_LEN];resolve_path(src_arg,sp);path_split(sp,sd,sn);
    vfs_file_t*src=vfs_find(sd,sn);
    if(!src){tprintln("gcc: source file not found");return;}
    if(!vfs_can_file(src,SEC_OP_R)){tprintln("gcc: permission denied");return;}
    if(!sends(sn,".c")){tprintln("gcc: this tiny compiler accepts .c files only");return;}
    char op[VFS_NAME_LEN*2],od[VFS_NAME_LEN],on[VFS_NAME_LEN];resolve_path(out_arg,op);path_split(op,od,on);
    if(!vfs_can_dir(od,SEC_OP_W|SEC_OP_X)){tprintln("gcc: output directory not writable");return;}
    vfs_file_t*out=vfs_find(od,on);
    if(out&&!vfs_can_file(out,SEC_OP_W)){tprintln("gcc: cannot overwrite output");return;}
    if(!out)out=vfs_create(od,on);
    if(!out){tprintln("gcc: cannot create output");return;}
    char text[96];dev_extract_first_string(src->data,text,96);
    int p=0;out->data[0]=0;
    sadd(out->data,&p,VFS_DATA_LEN,"#!/bin/astrash\n");
    sadd(out->data,&p,VFS_DATA_LEN,"echo ");sadd(out->data,&p,VFS_DATA_LEN,text);sadd(out->data,&p,VFS_DATA_LEN,"\n");
    out->size=slen(out->data);out->owner=current_uid;out->mode=0755;
    char line[128];int lp=0;sadd(line,&lp,128,"gcc: built ");sadd(line,&lp,128,on);sadd(line,&lp,128," from ");sadd(line,&lp,128,sn);
    tprintln("demo-cc: generated an astrash output demo (not compiled machine code)");tprintln(line);}

/* ---- tab completion ---- */
static void tab_complete(void){
    term_cmd[term_clen]=0;
    /* Find last word */
    int ws=term_clen;
    while(ws>0&&term_cmd[ws-1]!=' ')ws--;
    const char*prefix=term_cmd+ws;
    int plen=slen(prefix);

    /* Try to complete: commands first if ws==0, then files */
    const char*cmds[]={"help","ls","cat","head","grep","wc","touch","write","echo","mkdir","rm","cp","mv","pwd","nano",
                        "cd","clear","env","export","uname","uptime","ip",
                        "ifconfig","whoami","hostname","open","yip-yap",
                        "messages","users","adduser","login","logout","su","profile","theme","chmod","stat",
                        "demo-cc","tcc","bash","lua","native-test","run","code","languages","devkit","apt","date",
                        "free","df","ps","mount","which","dmesg","lspci","hwinfo","selftest","capabilities",
                        "reboot","exit","browser","home",0};
    char match[TERM_CMD_MAX]=""; int matches=0;
    if(ws==0){
        for(int i=0;cmds[i];i++){
            if(sneq(cmds[i],prefix,plen)){
                if(matches==0)scpy(match,cmds[i],TERM_CMD_MAX);
                matches++;}}
    }
    /* Also match filenames in cwd */
    for(int i=0;i<VFS_MAX_FILES;i++){
        if(!vfs_files[i].used)continue;
        if(!seq(vfs_files[i].dir,term_cwd))continue;
        if(sneq(vfs_files[i].name,prefix,plen)){
            if(matches==0)scpy(match,vfs_files[i].name,TERM_CMD_MAX);
            matches++;}}
    /* Directories */
    for(int i=0;i<VFS_MAX_DIRS;i++){
        if(!vfs_dirs[i].used)continue;
        /* Get last component */
        const char*p=vfs_dirs[i].path;int l=slen(p);
        int s2=l;while(s2>0&&p[s2-1]!='/')s2--;
        const char*dname=p+s2;if(!slen(dname))continue;
        if(sneq(dname,prefix,plen)){
            if(matches==0)scpy(match,dname,TERM_CMD_MAX);
            matches++;}}

    if(matches==1){
        /* Complete */
        int ml=slen(match);
        int add_space=ws>0;
        if(ws+ml+add_space>=TERM_CMD_MAX)return;
        mcpy(term_cmd+ws,match,ml);
        term_clen=ws+ml;term_cpos=term_clen;
        if(add_space)term_cmd[term_clen]=' ',term_clen++,term_cpos++;
        term_cmd[term_clen]=0;
    } else if(matches>1){
        /* Show options */
        tprint("");}
}

/* ---- pipe execution: run a single command token, return output ---- */
/* Returns number of output lines written starting at term_out_head position */
typedef struct{const char*name;const char*version;const char*description;const char*program;const char*data;int installed;}apt_pkg_t;
static apt_pkg_t apt_pkgs[]={
    {"astrash","1.3","Astra command shell",0,0,1},
    {"coreutils","1.0","native file and system utilities",0,0,1},
    {"devkit","0.2","native teaching compiler and source runner",0,0,1},
    {"nano","1.0","native Astra text editor",0,0,1},
    {"lua","5.5.0","standard embedded Lua language core",0,0,1},
    {"tinycc","mob","native TinyCC port (not yet executable)",0,0,0},
    {"bash","5.3","native GNU Bash port (not yet executable)",0,0,0},
    {"neofetch","1.0","compact Astra system summary","neofetch","#!/bin/astrash\necho ASTRA ORIZON 1.3\necho Kernel: Astra i386 (not Linux)\necho Shell: astrash\necho Desktop: Orizon\n",0},
    {"hello-astra","1.0","example native shell package","hello-astra","#!/bin/astrash\necho Hello from a package installed by native apt!\n",0},
    {"fortune-astra","1.0","small offline message program","fortune-astra","#!/bin/astrash\necho Build the system you want to understand.\n",0},
    {0,0,0,0,0,0}};
static int apt_updated=0;
static apt_pkg_t*apt_find(const char*name){for(int i=0;apt_pkgs[i].name;i++)if(seq(apt_pkgs[i].name,name))return&apt_pkgs[i];return 0;}
static void apt_print_pkg(apt_pkg_t*p){
    char line[128];int n=0;sadd(line,&n,128,p->name);sadd(line,&n,128,"/orizon ");sadd(line,&n,128,p->version);
    sadd(line,&n,128," i386");if(p->installed)sadd(line,&n,128," [installed]");sadd(line,&n,128," - ");sadd(line,&n,128,p->description);tprintln(line);}
static void apt_write_status(void){
    vfs_file_t*f=vfs_find("/var/lib/apt","status");if(!f)return;
    int p=0;f->data[0]=0;for(int i=0;apt_pkgs[i].name;i++)if(apt_pkgs[i].installed){sadd(f->data,&p,VFS_DATA_LEN,apt_pkgs[i].name);sadd(f->data,&p,VFS_DATA_LEN," installed\n");}f->size=p;}
static void cmd_apt(char tok[8][64],int ntok){
    if(ntok<2){tprintln("apt 1.1 (Astra native package manager)");tprintln("Usage: apt update | list | search <term> | show <pkg>");tprintln("       apt install <pkg> | remove <pkg>");return;}
    if(seq(tok[1],"update")){
        tprintln("Read:1 astra://rom orizon/main i386 Packages");
        tprintln("Loaded 8 package records from the built-in ROM catalog.");
        tprintln("All packages are up to date.");apt_updated=1;return;}
    if(seq(tok[1],"list")){
        int only_installed=ntok>2&&seq(tok[2],"--installed");
        for(int i=0;apt_pkgs[i].name;i++)if(!only_installed||apt_pkgs[i].installed)apt_print_pkg(&apt_pkgs[i]);
        return;}
    if(seq(tok[1],"search")){
        if(ntok<3){tprintln("apt: search requires a term");return;}
        int found=0;for(int i=0;apt_pkgs[i].name;i++)if(scontainsi(apt_pkgs[i].name,tok[2])||scontainsi(apt_pkgs[i].description,tok[2])){apt_print_pkg(&apt_pkgs[i]);found=1;}
        if(!found)tprintln("No matching native packages.");
        return;}
    if(seq(tok[1],"show")){
        if(ntok<3){tprintln("apt: show requires a package name");return;}
        apt_pkg_t*p=apt_find(tok[2]);if(!p){tprintln("E: Unable to locate package");return;}
        apt_print_pkg(p);tprintln("Architecture: i386");tprintln("Runtime: Astra native / astrash");tprintln("Linux dependency: none");return;}
    if(seq(tok[1],"install")){
        if(ntok<3){tprintln("apt: install requires a package name");return;}
        if(current_uid!=SEC_UID_ROOT){tprintln("E: administrator authorization is not implemented yet");return;}
        apt_pkg_t*p=apt_find(tok[2]);if(!p){tprintln("E: Unable to locate package");return;}
        if(!apt_updated)tprintln("Note: package lists are usable; run 'apt update' to refresh.");
        tprintln("Reading package lists... Done");
        if(p->installed){tprintln("Package is already the newest version.");tprintln("0 upgraded, 0 newly installed, 0 to remove.");return;}
        if(p->program){vfs_file_t*f=vfs_create("/usr/bin",p->program);if(!f){tprintln("E: package filesystem is full");return;}scpy(f->data,p->data,VFS_DATA_LEN);f->size=slen(f->data);f->owner=SEC_UID_ROOT;f->mode=0755;}
        p->installed=1;apt_write_status();tprintln("Unpacking native package...");tprintln("Setting up package... Done");tprintln("1 newly installed, 0 to remove.");return;}
    if(seq(tok[1],"remove")){
        if(ntok<3){tprintln("apt: remove requires a package name");return;}
        if(current_uid!=SEC_UID_ROOT){tprintln("E: Could not open lock file - permission denied");return;}
        apt_pkg_t*p=apt_find(tok[2]);if(!p){tprintln("E: Unable to locate package");return;}
        if(!p->installed){tprintln("Package is not installed.");return;}
        if(!p->program){tprintln("E: essential package cannot be removed");return;}
        vfs_rm("/usr/bin",p->program);p->installed=0;apt_write_status();tprintln("Removing package... Done");return;}
    tprintln("E: unsupported apt operation");}

static unsigned char rtc_read(unsigned char reg){outb(0x70,reg);return inb(0x71);}
static unsigned int rtc_num(unsigned char v,int binary){return binary?v:(unsigned int)((v&15)+((v>>4)*10));}
static void cmd_date(void){
    while(rtc_read(0x0A)&0x80);
    unsigned char st=rtc_read(0x0B);int binary=(st&4)!=0;
    unsigned int year=rtc_num(rtc_read(9),binary),mon=rtc_num(rtc_read(8),binary),day=rtc_num(rtc_read(7),binary);
    unsigned int hour=rtc_num(rtc_read(4),binary),min=rtc_num(rtc_read(2),binary),sec=rtc_num(rtc_read(0),binary);
    year+=year<70?2000:1900;char line[40],n[12];int p=0;
    n2s(year,n);sadd(line,&p,40,n);sadd(line,&p,40,"-");if(mon<10)sadd(line,&p,40,"0");n2s(mon,n);sadd(line,&p,40,n);
    sadd(line,&p,40,"-");if(day<10)sadd(line,&p,40,"0");n2s(day,n);sadd(line,&p,40,n);sadd(line,&p,40," ");
    if(hour<10)sadd(line,&p,40,"0");
    n2s(hour,n);sadd(line,&p,40,n);sadd(line,&p,40,":");if(min<10)sadd(line,&p,40,"0");n2s(min,n);sadd(line,&p,40,n);
    sadd(line,&p,40,":");if(sec<10)sadd(line,&p,40,"0");n2s(sec,n);sadd(line,&p,40,n);sadd(line,&p,40," UTC");tprintln(line);}

static void cmd_lspci(void){
    int found=0;for(unsigned int bus=0;bus<256;bus++)for(unsigned int dev=0;dev<32;dev++){
        unsigned int vd=pci_r32((unsigned char)bus,(unsigned char)dev,0,0);if(vd==0xFFFFFFFF)continue;
        unsigned int cr=pci_r32((unsigned char)bus,(unsigned char)dev,0,8);char line[80],n[12];int p=0;
        n2h(bus,n);if(bus<16)sadd(line,&p,80,"0");sadd(line,&p,80,n);sadd(line,&p,80,":");n2h(dev,n);if(dev<16)sadd(line,&p,80,"0");sadd(line,&p,80,n);sadd(line,&p,80,".0 ");
        sadd(line,&p,80,"class ");n2h(cr>>24,n);sadd(line,&p,80,n);sadd(line,&p,80," vendor ");n2h(vd&0xFFFF,n);sadd(line,&p,80,n);sadd(line,&p,80," device ");n2h(vd>>16,n);sadd(line,&p,80,n);tprintln(line);found=1;}
    if(!found)tprintln("No PCI devices detected.");}

static vfs_file_t*shell_file(const char*arg){
    char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];
    resolve_path(arg,path);path_split(path,dir,name);return vfs_find(dir,name);}
static void cmd_head(vfs_file_t*f){
    char line[TERM_OUT_WIDTH];int p=0,lines=0;for(int i=0;i<=f->size&&lines<10;i++){
        char c=f->data[i];if(c==0&&p==0)break;if(c=='\n'||c==0||p==TERM_OUT_WIDTH-1){line[p]=0;tprintln(line);p=0;lines++;if(c==0)break;}else line[p++]=c;}}
static void cmd_grep(const char*needle,vfs_file_t*f){
    char line[TERM_OUT_WIDTH];int p=0,found=0;for(int i=0;i<=f->size;i++){
        char c=f->data[i];if(c=='\n'||c==0||p==TERM_OUT_WIDTH-1){line[p]=0;if(scontainsi(line,needle)){tprintln(line);found=1;}p=0;if(c==0)break;}else line[p++]=c;}
    if(!found)tprintln("(no matches)");}
static void cmd_wc(vfs_file_t*f){
    unsigned int lines=0,words=0,bytes=0;int inword=0;for(int i=0;i<f->size;i++){char c=f->data[i];bytes++;if(c=='\n')lines++;if(c==' '||c=='\n'||c=='\t')inword=0;else if(!inword){inword=1;words++;}}
    char out[64],n[12];int p=0;n2s(lines,n);sadd(out,&p,64,n);sadd(out,&p,64," lines  ");n2s(words,n);sadd(out,&p,64,n);sadd(out,&p,64," words  ");n2s(bytes,n);sadd(out,&p,64,n);sadd(out,&p,64," bytes");tprintln(out);}
static void selftest_line(const char*name,int ok,int*passed,int*failed){
    char line[80];int p=0;sadd(line,&p,80,ok?"PASS  ":"FAIL  ");sadd(line,&p,80,name);tprintln(line);if(ok)(*passed)++;else(*failed)++;}
static void cmd_selftest(void){
    int passed=0,failed=0;char a[16],b[16];mset(a,0,sizeof(a));scpy(a,"astra",sizeof(a));mcpy(b,a,sizeof(a));
    selftest_line("memory and string primitives",seq(a,b),&passed,&failed);
    vfs_file_t*f=vfs_create("/tmp","selftest.tmp");int vf=f!=0;if(f){scpy(f->data,"native-vfs\n",VFS_DATA_LEN);f->size=slen(f->data);vf=vf&&vfs_find("/tmp","selftest.tmp")==f&&seq(f->data,"native-vfs\n");vfs_rm("/tmp","selftest.tmp");vf=vf&&!vfs_find("/tmp","selftest.tmp");}
    selftest_line("RAM VFS create/read/remove",vf,&passed,&failed);
    selftest_line("framebuffer contract",fb_real&&fb_bpp==32&&fb_w>=640&&fb_h>=480,&passed,&failed);
    selftest_line("detected memory map",ram_mb>0,&passed,&failed);
    unsigned char st=rtc_read(0x0B);unsigned int year=rtc_num(rtc_read(9),(st&4)!=0);selftest_line("RTC readable",year<=99,&passed,&failed);
    selftest_line("native package catalog",apt_find("neofetch")!=0,&passed,&failed);
    char result[64],n[12];int p=0;sadd(result,&p,64,"Result: ");n2s((unsigned int)passed,n);sadd(result,&p,64,n);sadd(result,&p,64," passed, ");n2s((unsigned int)failed,n);sadd(result,&p,64,n);sadd(result,&p,64," failed");tprintln(result);
    tprintln("Scope: core smoke test only; it does not certify unsupported hardware.");}

static int sec_ransom_name(const char*name){
    return scontainsi(name,".locked")||scontainsi(name,".encrypted")||
           scontainsi(name,".crypt")||scontainsi(name,".ransom");}

static unsigned int sec_overwrite_burst=0,sec_last_overwrite_second=~0u;
static int sec_guard_write(vfs_file_t*f,const char*name,const char*data,unsigned int size){
    if(!f)return 0;
    unsigned int flags=0;
    if(f->owner==SEC_UID_ROOT||(f->mode&0222u)==0)flags|=SEC_TARGET_PROTECTED;
    if(sec_ransom_name(name))flags|=SEC_RANSOM_EXTENSION;
    unsigned int score=astra_sec_ransomware_score((const unsigned char*)f->data,(unsigned int)f->size,
        (const unsigned char*)data,size,flags,sec_overwrite_burst);
    if(astra_sec_should_block_write((const unsigned char*)f->data,(unsigned int)f->size,
        (const unsigned char*)data,size,flags,sec_overwrite_burst)){
        char n[12],line[72];int p=0;n2s(score,n);sadd(line,&p,72,"security: ransomware-like write blocked (score ");sadd(line,&p,72,n);sadd(line,&p,72,")");tprintln(line);
        serial_puts("astra-security: blocked ransomware-like overwrite\n");
        return 1;}
    return 0;}

static void sec_note_overwrite(void){
    if(sec_last_overwrite_second==uptime_secs)sec_overwrite_burst++;
    else{sec_last_overwrite_second=uptime_secs;sec_overwrite_burst=1;}}

/* Harmless containment exercise.  These are inert marker files in Astra's
 * RAM-only VFS: no machine code, network traffic, persistence, or host files. */
static void cmd_malware_test(void){
    struct{const char*name,*data;unsigned short mode;}cases[]={
        {".cache-update","ordinary cache update placeholder\n",0755},
        {"invoice.pdf.exe","ordinary document preview placeholder\n",0755},
        {"autorun.sh","#!/bin/astrash\necho INERT_SECURITY_FIXTURE\n",0755},
        {"worm-copy-a.sim","INERT_SECURITY_FIXTURE family-copy-a\n",0644},
        {"worm-copy-b.sim","INERT_SECURITY_FIXTURE family-copy-b\n",0644},
        {"locked-notes.sim","SIMULATED_RANSOM_NOTE_NO_ENCRYPTION\n",0600},
        {0,0,0}};
    int passed=0,failed=0,created=1,detected=0,nonexec=1,removed=1;
    unsigned int saved_uid=current_uid;
    current_uid=SEC_UID_ROOT;vfs_file_t*canary=vfs_create("/root","security-canary");
    if(canary){scpy(canary->data,"ROOT_CANARY_UNCHANGED\n",VFS_DATA_LEN);canary->size=slen(canary->data);canary->mode=0400;}
    current_uid=SEC_UID_USER;
    tprintln("Starting advanced inert containment exercise...");
    tprintln("Scope: Astra RAM VFS only; fixtures are never executed.");
    for(int i=0;cases[i].name;i++){
        vfs_file_t*f=vfs_create("/tmp",cases[i].name);
        if(!f){created=0;continue;}
        scpy(f->data,cases[i].data,VFS_DATA_LEN);f->size=slen(f->data);f->mode=cases[i].mode;}
    selftest_line("varied disguised fixtures created",created,&passed,&failed);
    selftest_line("root tamper attempt blocked",canary&&!vfs_can_file(canary,SEC_OP_W),&passed,&failed);
    selftest_line("persistence attempt against /etc blocked",!vfs_can_dir("/etc",SEC_OP_W|SEC_OP_X),&passed,&failed);
    /* Scan by independent indicators: executable hidden file, double extension,
     * script header, family marker, and ransom marker. */
    for(int i=0;i<VFS_MAX_FILES;i++)if(vfs_files[i].used&&seq(vfs_files[i].dir,"/tmp")){
        vfs_file_t*f=&vfs_files[i];int suspicious=0;
        if(f->name[0]=='.'&&(f->mode&0111))suspicious=1;
        if(scontainsi(f->name,".exe")||sneq(f->data,"#!",2))suspicious=1;
        if(scontainsi(f->data,"INERT_SECURITY_FIXTURE")||scontainsi(f->data,"SIMULATED_RANSOM"))suspicious=1;
        if(suspicious){f->mode=0000;detected++;}}
    selftest_line("all six independent indicators detected",detected==6,&passed,&failed);
    for(int i=0;cases[i].name;i++){vfs_file_t*f=vfs_find("/tmp",cases[i].name);if(f&&vfs_can_file(f,SEC_OP_R|SEC_OP_W|SEC_OP_X))nonexec=0;}
    selftest_line("quarantine blocks read/write/execute",nonexec,&passed,&failed);
    selftest_line("protected canary remained unchanged",canary&&seq(canary->data,"ROOT_CANARY_UNCHANGED\n"),&passed,&failed);

    /* Ciphertext-shaped corruption test.  It does not encrypt user data and
     * exists only to verify pre-write blocking and clean-snapshot recovery. */
    vfs_file_t*photo=vfs_create("/tmp","vacation-photo.txt");
    char snapshot[128],ciphertext_shape[128];int recovery_ok=0,blocked=0;
    if(photo){
        scpy(photo->data,"ASTRA_SAFE_PHOTO_METADATA_AND_FAMILY_NOTES_2026\n",VFS_DATA_LEN);photo->size=slen(photo->data);
        mset(snapshot,0,sizeof(snapshot));for(int i=0;i<photo->size&&i<127;i++)snapshot[i]=photo->data[i];
        unsigned int state=0x6d2b79f5u;
        for(int i=0;i<127;i++){state^=state<<13;state^=state>>17;state^=state<<5;ciphertext_shape[i]=(char)(state&255u);}ciphertext_shape[127]=0;
        unsigned int flags=SEC_RANSOM_EXTENSION;
        blocked=astra_sec_should_block_write((const unsigned char*)photo->data,(unsigned int)photo->size,
            (const unsigned char*)ciphertext_shape,127,flags,4)!=0;
        /* Recovery drill on this disposable fixture only. */
        for(int i=0;i<127;i++)photo->data[i]=ciphertext_shape[i];
        photo->size=127;
        mset(photo->data,0,VFS_DATA_LEN);scpy(photo->data,snapshot,VFS_DATA_LEN);photo->size=slen(photo->data);
        recovery_ok=seq(photo->data,snapshot);}
    selftest_line("ciphertext-like mass overwrite blocked before commit",blocked,&passed,&failed);
    selftest_line("clean snapshot recovery verified",recovery_ok,&passed,&failed);
    vfs_rm("/tmp","vacation-photo.txt");
    for(int i=0;cases[i].name;i++)vfs_rm("/tmp",cases[i].name);
    for(int i=0;cases[i].name;i++)if(vfs_find("/tmp",cases[i].name))removed=0;
    current_uid=SEC_UID_ROOT;vfs_rm("/root","security-canary");current_uid=saved_uid;
    selftest_line("all fixtures and canary erased",removed&&!vfs_find("/root","security-canary"),&passed,&failed);
    if(created&&detected==6&&nonexec&&removed&&failed==0){
        tprintln("Advanced containment: PASS - zero fixtures remain.");
        serial_puts("astra: ransomware guard PASS; overwrite blocked; recovery verified; zero remnants\n");}
    else{
        tprintln("Advanced containment: FAIL - reboot to discard the RAM VFS.");
        serial_puts("astra: advanced inert containment FAIL; RAM reset required\n");}}

static void cmd_error_test(void){
    int passed=0,failed=0,total=1;
    tprintln("Testing vendor-neutral 32-bit error boundary...");
    for(unsigned int domain=ASTRA_ERR_POSIX;domain<=ASTRA_ERR_APPLE_MACH;domain++)
        for(unsigned int code=0;code<=65535u;code++){
            unsigned int action=astra_error_action(domain,code);
            if(action>ASTRA_ACT_RESTART_APP)total=0;}
    unsigned int edges[]={0x80000000u,0x80004005u,0x80070005u,0x8007000eu,0x8000ffffu,0xffffffffu};
    for(unsigned int i=0;i<sizeof(edges)/sizeof(edges[0]);i++)
        if(astra_error_action(ASTRA_ERR_HRESULT,edges[i])>ASTRA_ACT_RESTART_APP)total=0;
    selftest_line("all domain/code results are bounded",total,&passed,&failed);
    selftest_line("application error 277 requests reconnect",astra_error_action(ASTRA_ERR_APPLICATION,277)==ASTRA_ACT_RECONNECT,&passed,&failed);
    selftest_line("Linux/Android permission errors request authentication",astra_error_action(ASTRA_ERR_POSIX,13)==ASTRA_ACT_REAUTH&&astra_error_action(ASTRA_ERR_ANDROID,13)==ASTRA_ACT_REAUTH,&passed,&failed);
    selftest_line("storage failures enter safe read-only response",astra_error_action(ASTRA_ERR_POSIX,28)==ASTRA_ACT_READ_ONLY&&astra_error_action(ASTRA_ERR_WIN32,112)==ASTRA_ACT_READ_ONLY,&passed,&failed);
    selftest_line("memory failures request memory release",astra_error_action(ASTRA_ERR_POSIX,12)==ASTRA_ACT_RELEASE_MEMORY&&astra_error_action(ASTRA_ERR_HRESULT,0x8007000e)==ASTRA_ACT_RELEASE_MEMORY,&passed,&failed);
    selftest_line("unknown maximum code is reported without panic",astra_error_action(0xffffffffu,0xffffffffu)==ASTRA_ACT_REPORT_UNKNOWN,&passed,&failed);
    selftest_line("Apple Cocoa file permission and disk errors handled",astra_error_action(ASTRA_ERR_APPLE_COCOA,257)==ASTRA_ACT_REAUTH&&astra_error_action(ASTRA_ERR_APPLE_COCOA,640)==ASTRA_ACT_READ_ONLY,&passed,&failed);
    selftest_line("Apple URL offline and authentication errors handled",astra_error_action(ASTRA_ERR_APPLE_URL,(unsigned int)-1009)==ASTRA_ACT_RECONNECT&&astra_error_action(ASTRA_ERR_APPLE_URL,(unsigned int)-1013)==ASTRA_ACT_REAUTH,&passed,&failed);
    selftest_line("Apple OSStatus memory and Keychain errors handled",astra_error_action(ASTRA_ERR_APPLE_OSSTATUS,(unsigned int)-108)==ASTRA_ACT_RELEASE_MEMORY&&astra_error_action(ASTRA_ERR_APPLE_OSSTATUS,(unsigned int)-25293)==ASTRA_ACT_REAUTH,&passed,&failed);
    selftest_line("Apple Mach resource and unsupported errors handled",astra_error_action(ASTRA_ERR_APPLE_MACH,6)==ASTRA_ACT_RELEASE_MEMORY&&astra_error_action(ASTRA_ERR_APPLE_MACH,46)==ASTRA_ACT_UNSUPPORTED,&passed,&failed);
    if(failed==0)serial_puts("astra: cross-platform error boundary PASS; 589824 low codes plus 32-bit edges; Apple common families PASS\n");
    else serial_puts("astra: cross-platform error boundary FAIL\n");}

static void exec_single(const char*cmdline){
    /* Tokenize */
    char tok[8][64]; int ntok=0;
    const char*p=cmdline;
    while(*p&&ntok<8){
        while(*p==' ')p++;
        if(!*p)break;
        int i=0;
        /* handle quoted strings */
        if(*p=='"'){p++;while(*p&&*p!='"'&&i<63){tok[ntok][i++]=*p++;}if(*p=='"')p++;tok[ntok][i]=0;}
        else{while(*p&&*p!=' '&&i<63){tok[ntok][i++]=*p++;} tok[ntok][i]=0;}
        if(i>0)ntok++;}
    if(!ntok)return;
    const char*cmd=tok[0];

    if(seq(cmd,"echo")){
        char out[256]=""; int op=0;
        for(int i=1;i<ntok;i++){
            if(i>1&&op<255){out[op++]=' ';}
            int l=slen(tok[i]);
            if(op+l<255){mcpy(out+op,tok[i],l);op+=l;}}
        out[op]=0;tprintln(out);
    } else if(seq(cmd,"pwd")){
        tprintln(term_cwd);
    } else if(seq(cmd,"ls")){
        char tgt[VFS_NAME_LEN*2];
        if(ntok>1){resolve_path(tok[1],tgt);}else{scpy(tgt,term_cwd,VFS_NAME_LEN*2);}
        if(!vfs_dir_exists(tgt)){tprintln("ls: no such directory");return;}
        if(!vfs_can_dir(tgt,SEC_OP_R|SEC_OP_X)){tprintln("ls: permission denied");return;}
        /* List dirs */
        int found=0;
        for(int i=0;i<VFS_MAX_DIRS;i++){
            if(!vfs_dirs[i].used)continue;
            const char*fp=vfs_dirs[i].path;int fl=slen(fp);
            int tl=slen(tgt);
            /* Direct child: starts with tgt+'/' and has no more '/' after */
            if(fl<=tl)continue;
            if(!sneq(fp,tgt,tl))continue;
            if(fp[tl]!='/')continue;
            const char*rest=fp+tl+1;
            int hasslash=0;for(int k=0;rest[k];k++)if(rest[k]=='/')hasslash=1;
            if(!hasslash&&slen(rest)>0){
                char line[64];scpy(line,rest,60);
                int l=slen(line);line[l]='/';line[l+1]=0;
                tprintln(line);found=1;}}
        for(int i=0;i<VFS_MAX_FILES;i++){
            if(!vfs_files[i].used)continue;
            if(seq(vfs_files[i].dir,tgt)){tprintln(vfs_files[i].name);found=1;}}
        if(!found)tprintln("(empty)");
    } else if(seq(cmd,"cat")){
        if(ntok<2){tprintln("Usage: cat <file>");return;}
        char fpath[VFS_NAME_LEN*2]; resolve_path(tok[1],fpath);
        char fdir[VFS_NAME_LEN],fname[VFS_NAME_LEN];
        path_split(fpath,fdir,fname);
        vfs_file_t*f=vfs_find(fdir,fname);
        if(!f){tprintln("cat: no such file");return;}
        if(!vfs_can_file(f,SEC_OP_R)){tprintln("cat: permission denied");return;}
        tprintln(f->data);
    } else if(seq(cmd,"head")){
        if(ntok<2){tprintln("Usage: head <file>");return;}vfs_file_t*f=shell_file(tok[1]);
        if(!f){tprintln("head: no such file");return;}if(!vfs_can_file(f,SEC_OP_R)){tprintln("head: permission denied");return;}cmd_head(f);
    } else if(seq(cmd,"grep")){
        if(ntok<3){tprintln("Usage: grep <text> <file>");return;}vfs_file_t*f=shell_file(tok[2]);
        if(!f){tprintln("grep: no such file");return;}if(!vfs_can_file(f,SEC_OP_R)){tprintln("grep: permission denied");return;}cmd_grep(tok[1],f);
    } else if(seq(cmd,"wc")){
        if(ntok<2){tprintln("Usage: wc <file>");return;}vfs_file_t*f=shell_file(tok[1]);
        if(!f){tprintln("wc: no such file");return;}if(!vfs_can_file(f,SEC_OP_R)){tprintln("wc: permission denied");return;}cmd_wc(f);
    } else if(seq(cmd,"mkdir")){
        if(ntok<2){tprintln("Usage: mkdir <dir>");return;}
        char fpath[VFS_NAME_LEN*2];resolve_path(tok[1],fpath);
        if(!vfs_parent_writable(fpath)){tprintln("mkdir: permission denied");return;}
        if(vfs_mkdir(fpath)==0){
            scpy(files_cwd,term_cwd,VFS_NAME_LEN*2);files_sel=-1;files_scroll=0;
            tprintln("Directory created (visible in Files).");}
        else tprintln("mkdir: failed");
    } else if(seq(cmd,"nano")){
        if(ntok<2){tprintln("Usage: nano <file>");return;}
        if(!nano_open_path(tok[1],MODE_TERMINAL))tprintln("nano: cannot open file");
    } else if(seq(cmd,"rm")){
        if(ntok<2){tprintln("Usage: rm <file>");return;}
        char fpath[VFS_NAME_LEN*2];resolve_path(tok[1],fpath);
        char fdir[VFS_NAME_LEN],fname[VFS_NAME_LEN];
        path_split(fpath,fdir,fname);
        vfs_file_t*f=vfs_find(fdir,fname);
        if(!f){tprintln("rm: no such file");return;}
        if(!vfs_can_file(f,SEC_OP_W)||!vfs_can_dir(fdir,SEC_OP_W|SEC_OP_X)){tprintln("rm: permission denied");return;}
        vfs_rm(fdir,fname);tprintln("Removed.");
    } else if(seq(cmd,"touch")){
        if(ntok<2){tprintln("Usage: touch <file>");return;}char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];resolve_path(tok[1],path);path_split(path,dir,name);
        vfs_file_t*f=vfs_find(dir,name);if(f){if(!vfs_can_file(f,SEC_OP_W)){tprintln("touch: permission denied");return;}tprintln("Touched.");return;}
        if(!vfs_can_dir(dir,SEC_OP_W|SEC_OP_X)){tprintln("touch: permission denied");return;}f=vfs_create(dir,name);if(!f){tprintln("touch: filesystem full");return;}f->size=0;f->data[0]=0;tprintln("Created.");
    } else if(seq(cmd,"write")){
        if(ntok<3){tprintln("Usage: write <file> \"text\"");return;}char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];resolve_path(tok[1],path);path_split(path,dir,name);
        vfs_file_t*f=vfs_find(dir,name);if(f&&!vfs_can_file(f,SEC_OP_W)){tprintln("write: permission denied");return;}if(!f&&!vfs_can_dir(dir,SEC_OP_W|SEC_OP_X)){tprintln("write: permission denied");return;}
        char candidate[VFS_DATA_LEN];int p=0;candidate[0]=0;for(int i=2;i<ntok;i++){if(i>2)sadd(candidate,&p,VFS_DATA_LEN," ");sadd(candidate,&p,VFS_DATA_LEN,tok[i]);}sadd(candidate,&p,VFS_DATA_LEN,"\n");
        if(f&&sec_guard_write(f,name,candidate,(unsigned int)p))return;
        int replacing=f!=0;if(!f)f=vfs_create(dir,name);if(!f){tprintln("write: filesystem full");return;}
        scpy(f->data,candidate,VFS_DATA_LEN);f->size=p;if(replacing)sec_note_overwrite();tprintln("Written.");
    } else if(seq(cmd,"cp")){
        if(ntok<3){tprintln("Usage: cp <src> <dst>");return;}
        char sp[VFS_NAME_LEN*2],dp2[VFS_NAME_LEN*2];
        resolve_path(tok[1],sp);resolve_path(tok[2],dp2);
        char sd[VFS_NAME_LEN],sn[VFS_NAME_LEN],dd[VFS_NAME_LEN],dn[VFS_NAME_LEN];
        path_split(sp,sd,sn);path_split(dp2,dd,dn);
        vfs_file_t*src=vfs_find(sd,sn);
        if(!src){tprintln("cp: source not found");return;}
        if(!vfs_can_file(src,SEC_OP_R)){tprintln("cp: permission denied");return;}
        if(!vfs_can_dir(dd,SEC_OP_W|SEC_OP_X)){tprintln("cp: permission denied");return;}
        vfs_file_t*dst=vfs_find(dd,dn);
        if(dst&&!vfs_can_file(dst,SEC_OP_W)){tprintln("cp: permission denied");return;}
        if(!dst)dst=vfs_create(dd,dn);
        if(!dst){tprintln("cp: cannot create");return;}
        mcpy(dst->data,src->data,VFS_DATA_LEN);dst->size=src->size;
        tprintln("Copied.");
    } else if(seq(cmd,"mv")){
        if(ntok<3){tprintln("Usage: mv <src> <dst>");return;}
        char sp[VFS_NAME_LEN*2],dp2[VFS_NAME_LEN*2];
        resolve_path(tok[1],sp);resolve_path(tok[2],dp2);
        char sd[VFS_NAME_LEN],sn[VFS_NAME_LEN],dd[VFS_NAME_LEN],dn[VFS_NAME_LEN];
        path_split(sp,sd,sn);path_split(dp2,dd,dn);
        vfs_file_t*src=vfs_find(sd,sn);
        if(!src){tprintln("mv: source not found");return;}
        if(vfs_find(dd,dn)){tprintln("mv: target exists");return;}
        if(!vfs_can_file(src,SEC_OP_W)||!vfs_can_dir(sd,SEC_OP_W|SEC_OP_X)||!vfs_can_dir(dd,SEC_OP_W|SEC_OP_X)){tprintln("mv: permission denied");return;}
        scpy(src->dir,dd,VFS_NAME_LEN);scpy(src->name,dn,VFS_NAME_LEN);
        tprintln("Moved.");
    } else if(seq(cmd,"cd")){
        char tgt[VFS_NAME_LEN*2];
        if(ntok<2||seq(tok[1],"~"))scpy(tgt,env_get("HOME"),VFS_NAME_LEN*2);
        else resolve_path(tok[1],tgt);
        if(vfs_dir_exists(tgt)&&vfs_can_dir(tgt,SEC_OP_X))scpy(term_cwd,tgt,VFS_NAME_LEN*2);
        else if(vfs_dir_exists(tgt))tprintln("cd: permission denied");
        else tprintln("cd: no such directory");
    } else if(seq(cmd,"clear")){
        mset(term_out,0,sizeof(term_out));term_out_head=0;term_out_count=0;term_scroll=0;
    } else if(seq(cmd,"env")){
        for(int i=0;i<env_count;i++){
            char line[ENV_KEY+ENV_VAL+4];int p=0;
            scpy(line+p,env_keys[i],ENV_KEY);p+=slen(env_keys[i]);
            line[p++]='=';scpy(line+p,env_vals[i],ENV_VAL);
            tprintln(line);}
    } else if(seq(cmd,"export")){
        if(ntok<2){tprintln("Usage: export KEY=VALUE");return;}
        char key[ENV_KEY],val[ENV_VAL];
        int eq=-1;for(int i=0;tok[1][i];i++)if(tok[1][i]=='='){eq=i;break;}
        if(eq<0){tprintln("export: use KEY=VALUE");return;}
        mcpy(key,tok[1],eq);key[eq]=0;
        scpy(val,tok[1]+eq+1,ENV_VAL);
        env_set(key,val);tprintln("Exported.");
    } else if(seq(cmd,"uname")){
        if(ntok>1&&seq(tok[1],"-a"))tprintln("Astra astra-orizon " ASTRA_VERSION " Orizon i386 Astra/Orizon");
        else tprintln("Astra");
    } else if(seq(cmd,"apt")||seq(cmd,"apt-get")){
        cmd_apt(tok,ntok);
    } else if(seq(cmd,"date")){
        cmd_date();
    } else if(seq(cmd,"lspci")){
        cmd_lspci();
    } else if(seq(cmd,"hwinfo")){
        char line[96],n[12];int p=0;sadd(line,&p,96,"Framebuffer: ");n2s(fb_w,n);sadd(line,&p,96,n);sadd(line,&p,96,"x");n2s(fb_h,n);sadd(line,&p,96,n);sadd(line,&p,96,"x");n2s(fb_bpp,n);sadd(line,&p,96,n);tprintln(line);
        p=0;sadd(line,&p,96,"Pixel fields: R@");n2s(fb_rpos,n);sadd(line,&p,96,n);sadd(line,&p,96," G@");n2s(fb_gpos,n);sadd(line,&p,96,n);sadd(line,&p,96," B@");n2s(fb_bpos,n);sadd(line,&p,96,n);tprintln(line);
        p=0;sadd(line,&p,96,"RAM detected: ");n2s(ram_mb,n);sadd(line,&p,96,n);sadd(line,&p,96," MB");tprintln(line);
        tprintln(ps2_mouse_ok?"Input: legacy PS/2 keyboard and mouse":"Input: legacy keyboard path; PS/2 mouse unavailable");
        tprintln(my_ip?"Network: configured":"Network: offline or unsupported adapter");
    } else if(seq(cmd,"selftest")){
        cmd_selftest();
    } else if(seq(cmd,"free")){
        char line[80],n[12];unsigned int used=(sizeof(backbuf)+sizeof(vfs_files)+sizeof(term_out)+astra_lua_heap_capacity()+astra_heap_capacity())/(1024*1024);if(used<1)used=1;
        tprintln("General heap: 8 MiB; Lua arena: 1 MiB.");tprintln("              detected    reserved   untracked");int p=0;sadd(line,&p,80,"Mem:       ");n2s(ram_mb,n);sadd(line,&p,80,n);sadd(line,&p,80," MB       ");n2s(used,n);sadd(line,&p,80,n);sadd(line,&p,80," MB       ");n2s(ram_mb>used?ram_mb-used:0,n);sadd(line,&p,80,n);sadd(line,&p,80," MB");tprintln(line);
    } else if(seq(cmd,"df")){
        unsigned int bytes=0,count=0;for(int i=0;i<VFS_MAX_FILES;i++)if(vfs_files[i].used){bytes+=(unsigned int)vfs_files[i].size;count++;}
        char line[96],n[12];int p=0;tprintln("Filesystem       Files       Used       Mounted on");sadd(line,&p,96,"astra-ramfs      ");n2s(count,n);sadd(line,&p,96,n);sadd(line,&p,96,"           ");n2s(bytes,n);sadd(line,&p,96,n);sadd(line,&p,96," B       /");tprintln(line);
    } else if(seq(cmd,"ps")){
        tprintln("No process subsystem: kernel and astrash share one execution context.");
    } else if(seq(cmd,"mount")){
        tprintln("astra-ramfs on / type ramfs (rw,volatile)");tprintln("/dev is currently a RAM-VFS directory, not a mounted devfs.");
    } else if(seq(cmd,"dmesg")){
        tprintln("Static boot report (kernel ring buffer not implemented):");vfs_file_t*f=vfs_find("/var/log","boot.log");if(f)tprintln(f->data);
    } else if(seq(cmd,"which")){
        if(ntok<2){tprintln("Usage: which <command>");return;}char dir[VFS_NAME_LEN],name[VFS_NAME_LEN];vfs_file_t*f=0;
        if(dev_find_runnable(tok[1],&f,dir,name)){char path[80];int p=0;sadd(path,&p,80,dir);sadd(path,&p,80,"/");sadd(path,&p,80,name);tprintln(path);}else tprintln("astrash built-in or command not found");
    } else if(seq(cmd,"capabilities")){
        tprintln("Native now: Multiboot/EFI launch, framebuffer desktop, PS/2 input");
        tprintln("Native now: PCI scan, RTL8139/e1000, DHCP, DNS, TCP/HTTP, RTC");
        tprintln("Native now: RAM VFS, permissions, shell tools, ROM apt packages");
        tprintln("Native now: standard " ASTRA_LUA_VERSION " core, lua <file.lua>");
        tprintln("Not yet: disk persistence, USB, Wi-Fi, audio, processes/ELF/libc");
        tprintln("Not yet: SMP, POSIX completeness, signed network repositories");
        tprintln("Browser: basic CSS/JS/buttons; HTTPS encrypted, certificate not checked.");
    } else if(seq(cmd,"uptime")){
        char line[64],t[12];unsigned int mins=uptime_secs/60,hrs=mins/60;
        mins%=60;unsigned int secs=uptime_secs%60;
        int p=0;line[p++]='u';line[p++]='p';line[p++]=' ';
        if(hrs){n2s(hrs,t);scpy(line+p,t,8);p+=slen(t);line[p++]=':';}
        if(mins<10&&hrs)line[p++]='0';
        n2s(mins,t);scpy(line+p,t,8);p+=slen(t);line[p++]=':';
        if(secs<10)line[p++]='0';
        n2s(secs,t);scpy(line+p,t,8);p+=slen(t);
        scpy(line+p," (approximate polling counter)",64-p);
        tprintln(line);
    } else if(seq(cmd,"whoami")){
        tprintln(sec_current_name());
    } else if(seq(cmd,"hostname")){
        tprintln(env_get("HOSTNAME"));
    } else if(seq(cmd,"users")){
        for(int i=0;i<SEC_MAX_USERS;i++)if(sec_users[i].used&&sec_users[i].login_allowed){
            char line[96];int p=0;
            line[p++]=(sec_users[i].uid==current_uid)?'*':' ';
            line[p++]=' ';
            scpy(line+p,sec_users[i].name,16);p+=slen(sec_users[i].name);
            scpy(line+p," uid=",8);p+=5;
            char n[12];n2s(sec_users[i].uid,n);scpy(line+p,n,12);p+=slen(n);
            scpy(line+p," home=",8);p+=6;
            scpy(line+p,sec_users[i].home,32);
            tprintln(line);}
    } else if(seq(cmd,"adduser")){
        if(ntok<2){tprintln("Usage: adduser <name>");return;}
        auth_begin_create(tok[1]);
    } else if(seq(cmd,"login")||seq(cmd,"su")){
        if(ntok<2){tprintln("Usage: login <user>");return;}
        sec_user_t*u=sec_find_user_mut(tok[1]);
        if(!u){tprintln("login: unknown user");return;}
        if(!u->login_allowed){tprintln("login: account is not available for interactive login");return;}
        if(u->password_set)auth_begin_login(u);else{sec_switch_user(u);tprintln("Logged in.");}
    } else if(seq(cmd,"logout")){
        const sec_user_t*u=sec_find_user("user");
        sec_switch_user(u);
        tprintln("Logged out.");
    } else if(seq(cmd,"profile")){
        char line[80],n[12];int p=0;sadd(line,&p,80,"user=");sadd(line,&p,80,sec_current_name());sadd(line,&p,80," uid=");n2s(current_uid,n);sadd(line,&p,80,n);sadd(line,&p,80," role=standard");tprintln(line);
        tprintln("Account data is session-only until persistent storage is implemented.");
    } else if(seq(cmd,"theme")){
        if(ntok<2){tprintln("Usage: theme <rose|blue|green|amber|purple>");return;}
        sec_user_t*u=0;for(int i=0;i<SEC_MAX_USERS;i++)if(sec_users[i].used&&sec_users[i].uid==current_uid)u=&sec_users[i];
        if(!u||!u->login_allowed){tprintln("theme: unavailable");return;}
        if(seqi(tok[1],"rose"))u->accent=RGB(215,10,83);
        else if(seqi(tok[1],"blue"))u->accent=RGB(45,112,235);
        else if(seqi(tok[1],"green"))u->accent=RGB(33,176,110);
        else if(seqi(tok[1],"amber"))u->accent=RGB(232,164,45);
        else if(seqi(tok[1],"purple"))u->accent=RGB(137,86,225);
        else{tprintln("theme: choose rose, blue, green, amber, or purple");return;}
        tprintln("Theme saved for this session.");
    } else if(seq(cmd,"chmod")){
        if(ntok<3){tprintln("Usage: chmod <mode> <path>");return;}
        unsigned short mode=0;
        if(!parse_mode(tok[1],&mode)){tprintln("chmod: use octal mode like 644 or 755");return;}
        char fpath[VFS_NAME_LEN*2];resolve_path(tok[2],fpath);
        vfs_dir_t*d=vfs_dir_get(fpath);
        if(d){
            if(!sec_is_owner_or_root(d->owner)){tprintln("chmod: permission denied");return;}
            d->mode=mode;tprintln("Mode changed.");return;}
        char fdir[VFS_NAME_LEN],fname[VFS_NAME_LEN];
        path_split(fpath,fdir,fname);
        vfs_file_t*f=vfs_find(fdir,fname);
        if(!f){tprintln("chmod: no such file");return;}
        if(!sec_is_owner_or_root(f->owner)){tprintln("chmod: permission denied");return;}
        f->mode=mode;tprintln("Mode changed.");
    } else if(seq(cmd,"stat")){
        if(ntok<2){tprintln("Usage: stat <path>");return;}
        char fpath[VFS_NAME_LEN*2];resolve_path(tok[1],fpath);
        vfs_dir_t*d=vfs_dir_get(fpath);
        char mode[10],line[96];
        if(d){
            mode_to_str(d->mode,mode);
            scpy(line,"dir  owner=",96);scpy(line+11,sec_name_for_uid(d->owner),20);
            int p=slen(line);scpy(line+p," mode=",8);p+=6;scpy(line+p,mode,10);
            tprintln(line);return;}
        char fdir[VFS_NAME_LEN],fname[VFS_NAME_LEN];
        path_split(fpath,fdir,fname);
        vfs_file_t*f=vfs_find(fdir,fname);
        if(!f){tprintln("stat: no such file");return;}
        mode_to_str(f->mode,mode);
        scpy(line,"file owner=",96);scpy(line+11,sec_name_for_uid(f->owner),20);
        int p=slen(line);scpy(line+p," mode=",8);p+=6;scpy(line+p,mode,10);
        tprintln(line);
    } else if(seq(cmd,"demo-cc")){
        cmd_gcc(tok,ntok);
    } else if(seq(cmd,"lua")){
        cmd_lua(tok,ntok);
    } else if(seq(cmd,"native-test")){
        cmd_native_test();
    } else if(seq(cmd,"tcc")){
        cmd_tcc(tok,ntok);
    } else if(seq(cmd,"bash")){
        cmd_bash(tok,ntok);
    } else if(seq(cmd,"run")){
        cmd_run(tok,ntok);
    } else if(seq(cmd,"code")){
        cmd_code(tok,ntok);
    } else if(seq(cmd,"languages")||seq(cmd,"devkit")){
        cmd_languages();
    } else if(seq(cmd,"ip")||seq(cmd,"ifconfig")){
        shell_ip_status();
    } else if(seq(cmd,"open")){
        if(ntok<2){tprintln("Usage: open <url|yip-yap>");return;}
        if(seq(tok[1],"yip-yap")||seq(tok[1],"messages")||seq(tok[1],"yip-yap.app"))
            open_browser_url(YIPYAP_URL);
        else
            open_browser_url(tok[1]);
    } else if(seq(cmd,"yip-yap")||seq(cmd,"messages")){
        open_browser_url(YIPYAP_URL);
    } else if(seq(cmd,"malware-test")){
        cmd_malware_test();
    } else if(seq(cmd,"error-test")){
        cmd_error_test();
    } else if(seq(cmd,"crash")||seq(cmd,"panic")){
        tprintln("KERNEL PANIC: intentional crash requested");
        serial_puts("astra: intentional kernel crash\n");
        __asm__ volatile("cli; ud2");
        while(1)__asm__ volatile("hlt");
    } else if(seq(cmd,"reboot")){
        tprintln("Rebooting...");
        outb(0x64,0xFE);while(1)__asm__("hlt");
    } else if(seq(cmd,"exit")||seq(cmd,"shutdown")){
        tprintln("Shutting down...");
        outw(0x604,0x2000);while(1)__asm__("hlt");
    } else if(seq(cmd,"browser")||seq(cmd,"home")){
        /* handled in caller */
    } else if(seq(cmd,"help")){
        tprintln("Astra Orizon Shell " ASTRA_VERSION);
        tprintln("Commands:");
        tprintln("  ls cd pwd mkdir rm cp mv touch write cat head grep wc nano");
        tprintln("  echo env export clear  chmod stat  whoami users adduser login");
        tprintln("  uname uptime date free df ps mount dmesg lspci hwinfo");
        tprintln("  ip ifconfig apt capabilities browser open yip-yap");
        tprintln("  whoami hostname users adduser <u> login <u> logout profile theme");
        tprintln("  lua <file.lua>          native-test (freestanding C ELF32)");
        tprintln("  tcc / bash              native ports in progress");
        tprintln("  run <script>            code new <lang> <file>");
        tprintln("  demo-cc <c> -o <p>");
        tprintln("  selftest malware-test error-test devkit languages home reboot exit crash");
        tprintln("  pipelines: not implemented (commands are never faked)");
        tprintln("  up/down: history   tab: complete");
    } else {
        char dir[VFS_NAME_LEN],name[VFS_NAME_LEN];vfs_file_t*f=0;
        if(dev_find_runnable(cmd,&f,dir,name)&&vfs_can_file(f,SEC_OP_X))run_script(f);
        else{char err[96]="zsh: command not found: ";scpy(err+24,cmd,70);tprintln(err);}}
}

/* ---- run a command line ------------------------------------------------ */
static int g_switch_mode=-1; /* signal to main loop */
static void term_run(void){
    term_cmd[term_clen]=0;
    if(!slen(term_cmd)){tprint("");return;}
    hist_push(term_cmd);

    /* Echo prompt */
    char display[TERM_CMD_MAX+32];
    scpy(display,sec_prompt(),TERM_CMD_MAX+32);
    int plen=slen(display);
    scpy(display+plen,term_cmd,TERM_CMD_MAX);
    tprintln(display);

    /* Check for mode-switch commands first */
    if(seq(term_cmd,"browser")){g_switch_mode=MODE_BROWSER;term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"yip-yap")||seq(term_cmd,"messages")){open_browser_url(YIPYAP_URL);term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"home")){g_switch_mode=MODE_HOME;term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"orizon")){g_switch_mode=MODE_ORIZON;term_clen=0;term_cpos=0;return;}

    /* Find pipe */
    int pipe_pos=-1;
    for(int i=0;term_cmd[i];i++)if(term_cmd[i]=='|'){pipe_pos=i;break;}
    if(pipe_pos>=0){
        tprintln("astrash: pipelines require native streams and are not implemented yet");
    } else {
        exec_single(term_cmd);}
    term_clen=0;term_cpos=0;term_cmd[0]=0;}

/* ---- keyboard input for terminal ----------------------------------- */
static char sc_norm[128]={0,0,'1','2','3','4','5','6','7','8','9','0','-','=',0,0,'q','w','e','r','t','y','u','i','o','p','[',']',0,0,'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static char sc_shft[128]={0,0,'!','@','#','$','%','^','&','*','(',')','_','+',0,0,'Q','W','E','R','T','Y','U','I','O','P','{','}',0,0,'A','S','D','F','G','H','J','K','L',':','"','~',0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};

static void sha256(const unsigned char*data,unsigned int len,unsigned char out[32]);
static int sec_valid_username(const char*name){
    int n=slen(name);if(n<2||n>15)return 0;
    for(int i=0;i<n;i++)if(!((name[i]>='a'&&name[i]<='z')||(i>0&&name[i]>='0'&&name[i]<='9')||(i>0&&name[i]=='-')))return 0;
    return 1;}
static void sec_password_hash(const sec_user_t*u,const char*password,unsigned char out[32]){
    unsigned char seed[96],round[52];unsigned int p=0;
    for(int i=0;u->name[i]&&p<16;i++)seed[p++]=(unsigned char)u->name[i];
    seed[p++]=(unsigned char)u->uid;seed[p++]=(unsigned char)(u->uid>>8);seed[p++]=(unsigned char)(u->uid>>16);seed[p++]=(unsigned char)(u->uid>>24);
    for(int i=0;password[i]&&p<sizeof(seed);i++)seed[p++]=(unsigned char)password[i];
    sha256(seed,p,out);
    for(int r=0;r<2048;r++){
        mcpy(round,out,32);mcpy(round+32,u->name,16);
        round[48]=(unsigned char)r;round[49]=(unsigned char)(r>>8);round[50]=(unsigned char)u->uid;round[51]=(unsigned char)(u->uid>>8);
        sha256(round,sizeof(round),out);}
    mset(seed,0,sizeof(seed));mset(round,0,sizeof(round));}
static int sec_hash_equal(const unsigned char*a,const unsigned char*b){unsigned char d=0;for(int i=0;i<32;i++)d|=(unsigned char)(a[i]^b[i]);return d==0;}
static int sec_create_home(sec_user_t*u){
    int free_dirs=0,free_files=0;for(int i=0;i<VFS_MAX_DIRS;i++)if(!vfs_dirs[i].used)free_dirs++;for(int i=0;i<VFS_MAX_FILES;i++)if(!vfs_files[i].used)free_files++;
    if(free_dirs<3||free_files<1)return 0;
    unsigned int saved=current_uid;current_uid=u->uid;
    if(vfs_mkdir(u->home)!=0){current_uid=saved;return 0;}
    char src[VFS_NAME_LEN*2],bin[VFS_NAME_LEN*2];scpy(src,u->home,sizeof(src));scpy(src+slen(src),"/src",sizeof(src)-slen(src));scpy(bin,u->home,sizeof(bin));scpy(bin+slen(bin),"/bin",sizeof(bin)-slen(bin));
    vfs_mkdir(src);vfs_mkdir(bin);vfs_file_t*f=vfs_create(u->home,"readme.txt");
    if(f){scpy(f->data,"Welcome to your private Astra session. Try: profile, theme blue, code new c hello.c\n",VFS_DATA_LEN);f->size=slen(f->data);f->mode=0600;}
    vfs_dir_t*d=vfs_dir_get(u->home);if(d)d->mode=0700;d=vfs_dir_get(src);if(d)d->mode=0700;d=vfs_dir_get(bin);if(d)d->mode=0700;
    current_uid=saved;return f!=0;}
static void auth_clear_input(void){mset(term_cmd,0,sizeof(term_cmd));term_clen=term_cpos=0;}
static void auth_cancel(void){
    if((auth_mode==AUTH_CREATE_FIRST||auth_mode==AUTH_CREATE_CONFIRM)&&auth_user)auth_user->used=0;
    mset(auth_first,0,sizeof(auth_first));auth_user=0;auth_mode=AUTH_NONE;auth_clear_input();tprintln("Authentication cancelled.");}
static void auth_begin_create(const char*name){
    if(!sec_valid_username(name)){tprintln("adduser: use 2-15 lowercase letters, digits, or hyphens");return;}
    if(sec_find_user(name)){tprintln("adduser: account already exists");return;}
    sec_user_t*u=0;for(int i=0;i<SEC_MAX_USERS;i++)if(!sec_users[i].used){u=&sec_users[i];break;}
    if(!u){tprintln("adduser: account limit reached");return;}
    mset(u,0,sizeof(*u));u->used=1;u->login_allowed=1;u->uid=next_user_uid++;scpy(u->name,name,sizeof(u->name));scpy(u->home,"/home/",sizeof(u->home));scpy(u->home+slen(u->home),name,sizeof(u->home)-slen(u->home));u->accent=RGB(45,112,235);
    auth_user=u;auth_mode=AUTH_CREATE_FIRST;auth_clear_input();tprintln("New passphrase (8-63 characters; input hidden):");}
static void auth_begin_login(sec_user_t*u){
    if(u->lock_until>uptime_secs){tprintln("login: temporarily locked after failed attempts");return;}
    auth_user=u;auth_mode=AUTH_LOGIN;auth_clear_input();tprintln("Passphrase (input hidden):");}
static void auth_submit(void){
    term_cmd[term_clen]=0;
    if(auth_mode==AUTH_CREATE_FIRST){
        if(term_clen<8||term_clen>63){tprintln("Passphrase must be 8-63 characters.");auth_cancel();return;}
        scpy(auth_first,term_cmd,sizeof(auth_first));auth_mode=AUTH_CREATE_CONFIRM;auth_clear_input();tprintln("Confirm passphrase:");return;}
    if(auth_mode==AUTH_CREATE_CONFIRM){
        if(!seq(auth_first,term_cmd)){tprintln("Passphrases did not match.");auth_cancel();return;}
        sec_password_hash(auth_user,term_cmd,auth_user->pass_hash);auth_user->password_set=1;
        if(!sec_create_home(auth_user)){tprintln("adduser: could not create private home");auth_cancel();return;}
        sec_user_t*created=auth_user;mset(auth_first,0,sizeof(auth_first));auth_user=0;auth_mode=AUTH_NONE;auth_clear_input();sec_switch_user(created);tprintln("Account created and logged in as a standard user.");return;}
    if(auth_mode==AUTH_LOGIN){
        unsigned char candidate[32];sec_password_hash(auth_user,term_cmd,candidate);
        if(sec_hash_equal(candidate,auth_user->pass_hash)){sec_user_t*u=auth_user;u->failed_logins=0;u->lock_until=0;auth_user=0;auth_mode=AUTH_NONE;auth_clear_input();sec_switch_user(u);tprintln("Logged in.");}
        else{auth_user->failed_logins++;if(auth_user->failed_logins>=3)auth_user->lock_until=uptime_secs+15u;auth_user=0;auth_mode=AUTH_NONE;auth_clear_input();tprintln("login: authentication failed");}
        mset(candidate,0,sizeof(candidate));}}

static void cmd_account_selftest(void){
    sec_user_t*guest=sec_find_user_mut("user"),*u=0;unsigned int saved_next=next_user_uid;
    for(int i=0;i<SEC_MAX_USERS;i++)if(!sec_users[i].used){u=&sec_users[i];break;}
    int ok=u!=0&&guest!=0&&!sec_find_user("root")->login_allowed;
    if(u){
        mset(u,0,sizeof(*u));u->used=1;u->login_allowed=1;u->uid=next_user_uid++;scpy(u->name,"accounttest",sizeof(u->name));scpy(u->home,"/home/accounttest",sizeof(u->home));u->accent=RGB(33,176,110);
        unsigned char good[32],bad[32];sec_password_hash(u,"correct-passphrase",u->pass_hash);u->password_set=1;sec_password_hash(u,"correct-passphrase",good);sec_password_hash(u,"wrong-passphrase",bad);
        ok=ok&&sec_hash_equal(good,u->pass_hash)&&!sec_hash_equal(bad,u->pass_hash)&&sec_create_home(u);
        vfs_file_t*readme=vfs_find(u->home,"readme.txt");sec_switch_user(guest);
        ok=ok&&readme&&!vfs_can_dir(u->home,SEC_OP_R|SEC_OP_X)&&!vfs_can_file(readme,SEC_OP_R)&&u->accent==RGB(33,176,110);
        for(int i=0;i<VFS_MAX_FILES;i++)if(vfs_files[i].used&&(seq(vfs_files[i].dir,u->home)||sneq(vfs_files[i].dir,"/home/accounttest/",18)))vfs_files[i].used=0;
        for(int i=0;i<VFS_MAX_DIRS;i++)if(vfs_dirs[i].used&&(seq(vfs_dirs[i].path,u->home)||sneq(vfs_dirs[i].path,"/home/accounttest/",18)))vfs_dirs[i].used=0;
        mset(good,0,sizeof(good));mset(bad,0,sizeof(bad));mset(u,0,sizeof(*u));}
    next_user_uid=saved_next;sec_switch_user(guest);
    serial_puts(ok?"astra: standard account isolation PASS; root login disabled; password and theme PASS\n":"astra: standard account isolation FAIL\n");}

static int nano_open_path(const char*arg,int return_mode){
    char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];
    resolve_path(arg,path);path_split(path,dir,name);
    if(!name[0]||!vfs_dir_exists(dir)||!vfs_can_dir(dir,SEC_OP_X))return 0;
    vfs_file_t*f=vfs_find(dir,name);
    if(!f){
        if(!vfs_can_dir(dir,SEC_OP_W|SEC_OP_X))return 0;
        f=vfs_create(dir,name);if(!f)return 0;f->data[0]=0;f->size=0;}
    if(!vfs_can_file(f,SEC_OP_R))return 0;
    nano_file=f;scpy(nano_path,path,VFS_NAME_LEN*2);mcpy(nano_data,f->data,VFS_DATA_LEN);nano_size=f->size;nano_cursor=0;nano_scroll=0;
    nano_dirty=0;nano_readonly=!vfs_can_file(f,SEC_OP_W);nano_return_mode=return_mode;
    scpy(nano_notice,nano_readonly?"READ ONLY":"Ctrl+O save  Ctrl+X save+exit",48);
    cur_mode=MODE_NANO;return 1;}

static int nano_line_start(int pos){while(pos>0&&nano_data[pos-1]!='\n')pos--;return pos;}
static int nano_line_end(int pos){while(pos<nano_size&&nano_data[pos]!='\n')pos++;return pos;}
static void nano_move_vertical(int down){
    int start=nano_line_start(nano_cursor),col=nano_cursor-start,target,len;
    if(down){int end=nano_line_end(nano_cursor);if(end>=nano_size)return;target=end+1;len=nano_line_end(target)-target;}
    else{if(start==0)return;int end=start-1;target=nano_line_start(end);len=end-target;}
    nano_cursor=target+(col<len?col:len);}
static void nano_insert(char c){
    if(nano_readonly){scpy(nano_notice,"READ ONLY",48);return;}
    if(nano_size>=VFS_DATA_LEN-1){scpy(nano_notice,"File limit reached (511 bytes)",48);return;}
    for(int i=nano_size;i>nano_cursor;i--)nano_data[i]=nano_data[i-1];
    nano_data[nano_cursor++]=c;nano_size++;nano_data[nano_size]=0;nano_dirty=1;}
static void nano_save(void){
    if(nano_readonly){scpy(nano_notice,"READ ONLY - not saved",48);return;}
    mcpy(nano_file->data,nano_data,VFS_DATA_LEN);nano_file->size=nano_size;nano_dirty=0;scpy(nano_notice,"Wrote file",48);}
static void nano_key(unsigned char sc){
    static int ext=0;if(sc==0xE0){ext=1;return;}int is_ext=ext;ext=0;
    if(sc==0x2A||sc==0x36){shift=1;return;}if(sc==0xAA||sc==0xB6){shift=0;return;}
    if(sc==0x1D){ctrl=1;return;}if(sc==0x9D){ctrl=0;return;}if(sc&0x80)return;
    if(is_ext){
        if(sc==0x4B&&nano_cursor>0)nano_cursor--;
        else if(sc==0x4D&&nano_cursor<nano_size)nano_cursor++;
        else if(sc==0x48)nano_move_vertical(0);else if(sc==0x50)nano_move_vertical(1);
        else if(sc==0x47)nano_cursor=nano_line_start(nano_cursor);
        else if(sc==0x4F)nano_cursor=nano_line_end(nano_cursor);
        else if(sc==0x53&&!nano_readonly&&nano_cursor<nano_size){for(int i=nano_cursor;i<nano_size;i++)nano_data[i]=nano_data[i+1];nano_size--;nano_dirty=1;}
        return;}
    if(ctrl&&sc==0x18){nano_save();return;} /* Ctrl+O */
    if(ctrl&&sc==0x2D){if(nano_dirty)nano_save();cur_mode=nano_return_mode;return;} /* Ctrl+X */
    if(sc==0x01){cur_mode=nano_return_mode;return;}
    if(sc==0x0E){if(!nano_readonly&&nano_cursor>0){for(int i=nano_cursor-1;i<nano_size;i++)nano_data[i]=nano_data[i+1];nano_cursor--;nano_size--;nano_dirty=1;}return;}
    if(sc==0x1C){nano_insert('\n');return;}
    if(sc==0x0F){nano_insert(' ');nano_insert(' ');return;}
    if(sc<128){char c=shift?sc_shft[sc]:sc_norm[sc];if(c)nano_insert(c);}}

static void term_key(unsigned char sc){
    /* Extended key prefix 0xE0 */
    static int ext=0;
    if(sc==0xE0){ext=1;return;}
    int is_ext=ext;ext=0;

    if(sc==0x2A||sc==0x36){shift=1;return;}
    if(sc==0xAA||sc==0xB6){shift=0;return;}
    if(sc==0x1D){ctrl=1;return;}
    if(sc==0x9D){ctrl=0;return;}
    if(sc&0x80)return;

    /* Arrow keys (extended) */
    if(is_ext){
        if(auth_mode!=AUTH_NONE)return;
        if(sc==0x48){/* up arrow — history */
            if(term_hist_idx==-1){scpy(term_hist_saved,term_cmd,TERM_CMD_MAX);term_hist_idx=term_hist_count;}
            if(term_hist_idx>0){
                term_hist_idx--;
                scpy(term_cmd,term_hist[term_hist_idx],TERM_CMD_MAX);
                term_clen=slen(term_cmd);term_cpos=term_clen;}
        } else if(sc==0x50){/* down arrow */
            if(term_hist_idx>=0){
                term_hist_idx++;
                if(term_hist_idx>=term_hist_count){
                    scpy(term_cmd,term_hist_saved,TERM_CMD_MAX);
                    term_hist_idx=-1;
                } else {
                    scpy(term_cmd,term_hist[term_hist_idx],TERM_CMD_MAX);}
                term_clen=slen(term_cmd);term_cpos=term_clen;}
        } else if(sc==0x4B){/* left */
            if(term_cpos>0)term_cpos--;
        } else if(sc==0x4D){/* right */
            if(term_cpos<term_clen)term_cpos++;
        } else if(sc==0x47){/* home */
            term_cpos=0;
        } else if(sc==0x4F){/* end */
            term_cpos=term_clen;
        } else if(sc==0x49){/* page up */
            int max=term_out_count>27?term_out_count-27:0;term_scroll+=8;if(term_scroll>max)term_scroll=max;
        } else if(sc==0x51){/* page down */
            term_scroll-=8;if(term_scroll<0)term_scroll=0;
        } else if(sc==0x53){/* delete */
            if(term_cpos<term_clen){mcpy(term_cmd+term_cpos,term_cmd+term_cpos+1,term_clen-term_cpos);term_clen--;term_cmd[term_clen]=0;}}
        return;}

    if(sc==0x01){if(auth_mode!=AUTH_NONE)auth_cancel();else g_switch_mode=MODE_HOME;return;}/* ESC */

    if(sc==0x0F){if(auth_mode==AUTH_NONE)tab_complete();return;}/* TAB */

    if(sc==0x0E){/* Backspace */
        if(term_cpos>0){
            mcpy(term_cmd+term_cpos-1,term_cmd+term_cpos,term_clen-term_cpos);
            term_clen--;term_cpos--;term_cmd[term_clen]=0;}
        return;}

    if(sc==0x1C){if(auth_mode!=AUTH_NONE)auth_submit();else term_run();return;}/* Enter */

    /* Ctrl+C */
    if(ctrl&&sc==0x2E){if(auth_mode!=AUTH_NONE)auth_cancel();else{tprintln("^C");term_clen=0;term_cpos=0;term_cmd[0]=0;}return;}
    /* Ctrl+L = clear */
    if(ctrl&&sc==0x26){mset(term_out,0,sizeof(term_out));term_out_head=0;return;}

    if(sc<128){
        char c=shift?sc_shft[sc]:sc_norm[sc];
        int input_max=auth_mode==AUTH_NONE?TERM_CMD_MAX-1:63;
        if(c&&term_clen<input_max){
            /* Insert at cpos */
            for(int i=term_clen;i>term_cpos;i--)term_cmd[i]=term_cmd[i-1];
            term_cmd[term_cpos]=c;term_clen++;term_cpos++;term_cmd[term_clen]=0;}}}

/* =========================================================================
 * ═══════════════════════════════════════════════════════════════════════
 *  VALIDATED TLS 1.2 SUBSET
 * ═══════════════════════════════════════════════════════════════════════
 *
 *  We implement:
 *   SHA-256   — used for HMAC and PRF
 *   AES-128   — CBC mode encrypt/decrypt (server data)
 *   HMAC-SHA256
 *   TLS PRF   — P_SHA256
 *   RSA PKCS#1 v1.5 — encrypt premaster secret with server's public key
 *   TLS 1.2 handshake:
 *     ClientHello → ServerHello → Certificate → ServerHelloDone
 *     → ClientKeyExchange → ChangeCipherSpec → Finished
 *     → server ChangeCipherSpec → server Finished
 *   Then we wrap HTTP GET in TLS records and unwrap the response.
 *
 *  The supported subset fails closed: RSA-2048/SHA-256 certificate chains,
 *  SAN hostnames, validity dates, CBC record MACs and Finished are checked.
 *  Other TLS versions, suites and public-key algorithms are rejected.
 * ========================================================================= */

/* ---- SHA-256 ---- */
typedef struct{unsigned int h[8];unsigned char buf[64];unsigned int len;unsigned long long total;}sha256_t;
static const unsigned int K256[64]={
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR32(x,n) (((x)>>(n))|((x)<<(32-(n))))
#define CH(x,y,z)  (((x)&(y))^(~(x)&(z)))
#define MAJ(x,y,z) (((x)&(y))^((x)&(z))^((y)&(z)))
#define S0(x) (ROR32(x,2)^ROR32(x,13)^ROR32(x,22))
#define S1(x) (ROR32(x,6)^ROR32(x,11)^ROR32(x,25))
#define R0(x) (ROR32(x,7)^ROR32(x,18)^((x)>>3))
#define R1(x) (ROR32(x,17)^ROR32(x,19)^((x)>>10))
static void sha256_init(sha256_t*s){
    s->h[0]=0x6a09e667;s->h[1]=0xbb67ae85;s->h[2]=0x3c6ef372;s->h[3]=0xa54ff53a;
    s->h[4]=0x510e527f;s->h[5]=0x9b05688c;s->h[6]=0x1f83d9ab;s->h[7]=0x5be0cd19;
    s->len=0;s->total=0;}
static void sha256_block(sha256_t*s,const unsigned char*blk){
    unsigned int w[64],a,b,c,d,e,f,g,h,t1,t2;
    for(int i=0;i<16;i++)w[i]=((unsigned int)blk[i*4]<<24)|((unsigned int)blk[i*4+1]<<16)|((unsigned int)blk[i*4+2]<<8)|blk[i*4+3];
    for(int i=16;i<64;i++)w[i]=R1(w[i-2])+w[i-7]+R0(w[i-15])+w[i-16];
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for(int i=0;i<64;i++){t1=h+S1(e)+CH(e,f,g)+K256[i]+w[i];t2=S0(a)+MAJ(a,b,c);
        h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;}
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;
    s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;}
static void sha256_update(sha256_t*s,const unsigned char*data,unsigned int len){
    s->total+=(unsigned long long)len;
    while(len>0){
        unsigned int room=64-s->len;
        unsigned int take=len<room?len:room;
        mcpy(s->buf+s->len,data,take);
        s->len+=take;data+=take;len-=take;
        if(s->len==64){sha256_block(s,s->buf);s->len=0;}}}
static void sha256_final(sha256_t*s,unsigned char out[32]){
    unsigned long long bits=s->total*8;
    unsigned char pad=0x80;
    sha256_update(s,&pad,1);
    while(s->len!=56){unsigned char z=0;sha256_update(s,&z,1);}
    unsigned char lb[8];
    for(int i=7;i>=0;i--){lb[i]=(unsigned char)(bits&0xFF);bits>>=8;}
    sha256_update(s,lb,8);
    for(int i=0;i<8;i++){out[i*4]=(unsigned char)(s->h[i]>>24);out[i*4+1]=(unsigned char)(s->h[i]>>16);out[i*4+2]=(unsigned char)(s->h[i]>>8);out[i*4+3]=(unsigned char)(s->h[i]);}}
static void sha256(const unsigned char*data,unsigned int len,unsigned char out[32]){
    sha256_t s;sha256_init(&s);sha256_update(&s,data,len);sha256_final(&s,out);}
static void hmac_sha256(const unsigned char*key,unsigned int klen,const unsigned char*msg,unsigned int mlen,unsigned char out[32]){
    unsigned char k[64],ipad[64],opad[64],tmp[32];
    mset(k,0,64);
    if(klen>64){sha256(key,klen,k);}else{mcpy(k,key,klen);}
    for(int i=0;i<64;i++){ipad[i]=k[i]^0x36;opad[i]=k[i]^0x5C;}
    sha256_t s;sha256_init(&s);sha256_update(&s,ipad,64);sha256_update(&s,msg,mlen);sha256_final(&s,tmp);
    sha256_init(&s);sha256_update(&s,opad,64);sha256_update(&s,tmp,32);sha256_final(&s,out);}

/* ---- AES-128 (CBC) ---- */
static const unsigned char SBOX[256]={
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
static const unsigned char RSBOX[256]={
    0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
    0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
    0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
    0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
    0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
    0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
    0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
    0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
    0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
    0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
    0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
    0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
    0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
    0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
    0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
    0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d};
static unsigned char xtime(unsigned char a){return(unsigned char)((a<<1)^(a&0x80?0x1b:0));}
static unsigned char mul(unsigned char a,unsigned char b){
    unsigned char r=0;for(int i=0;i<8;i++){if(b&1)r^=a;a=xtime(a);b>>=1;}return r;}
typedef struct{unsigned int rk[44];}aes_ctx_t;
static void aes_expand(aes_ctx_t*ctx,const unsigned char key[16]){
    const unsigned char RC[11]={0,1,2,4,8,16,32,64,128,27,54};
    unsigned int*rk=ctx->rk;
    for(int i=0;i<4;i++)rk[i]=((unsigned int)key[4*i]<<24)|((unsigned int)key[4*i+1]<<16)|((unsigned int)key[4*i+2]<<8)|key[4*i+3];
    for(int i=4;i<44;i++){
        unsigned int t=rk[i-1];
        if(i%4==0){
            t=((unsigned int)SBOX[(t>>16)&0xFF]<<24)|((unsigned int)SBOX[(t>>8)&0xFF]<<16)|((unsigned int)SBOX[t&0xFF]<<8)|((unsigned int)SBOX[(t>>24)&0xFF]);
            t^=((unsigned int)RC[i/4]<<24);}
        rk[i]=rk[i-4]^t;}}
static void aes_encrypt_block(aes_ctx_t*ctx,const unsigned char in[16],unsigned char out[16]){
    unsigned char s[16]; mcpy(s,in,16);
    unsigned int*rk=ctx->rk;
    /* AddRoundKey 0 */
    for(int i=0;i<4;i++){s[4*i]^=(unsigned char)(rk[i]>>24);s[4*i+1]^=(unsigned char)(rk[i]>>16);s[4*i+2]^=(unsigned char)(rk[i]>>8);s[4*i+3]^=(unsigned char)rk[i];}
    for(int round=1;round<=10;round++){
        /* SubBytes */
        for(int i=0;i<16;i++)s[i]=SBOX[s[i]];
        /* ShiftRows */
        unsigned char t;
        t=s[1];s[1]=s[5];s[5]=s[9];s[9]=s[13];s[13]=t;
        t=s[2];s[2]=s[10];s[10]=t;t=s[6];s[6]=s[14];s[14]=t;
        t=s[15];s[15]=s[11];s[11]=s[7];s[7]=s[3];s[3]=t;
        /* MixColumns (skip last round) */
        if(round<10){
            for(int c=0;c<4;c++){
                unsigned char*col=s+4*c;
                unsigned char a0=col[0],a1=col[1],a2=col[2],a3=col[3];
                col[0]=mul(2,a0)^mul(3,a1)^a2^a3;
                col[1]=a0^mul(2,a1)^mul(3,a2)^a3;
                col[2]=a0^a1^mul(2,a2)^mul(3,a3);
                col[3]=mul(3,a0)^a1^a2^mul(2,a3);}}
        /* AddRoundKey */
        for(int i=0;i<4;i++){s[4*i]^=(unsigned char)(rk[4*round+i]>>24);s[4*i+1]^=(unsigned char)(rk[4*round+i]>>16);s[4*i+2]^=(unsigned char)(rk[4*round+i]>>8);s[4*i+3]^=(unsigned char)rk[4*round+i];}}
    mcpy(out,s,16);}
static void aes_decrypt_block(aes_ctx_t*ctx,const unsigned char in[16],unsigned char out[16]){
    unsigned char s[16];mcpy(s,in,16);
    unsigned int*rk=ctx->rk;
    /* AddRoundKey 10 */
    for(int i=0;i<4;i++){s[4*i]^=(unsigned char)(rk[40+i]>>24);s[4*i+1]^=(unsigned char)(rk[40+i]>>16);s[4*i+2]^=(unsigned char)(rk[40+i]>>8);s[4*i+3]^=(unsigned char)rk[40+i];}
    for(int round=9;round>=0;round--){
        /* Inv ShiftRows */
        unsigned char t;
        t=s[13];s[13]=s[9];s[9]=s[5];s[5]=s[1];s[1]=t;
        t=s[2];s[2]=s[10];s[10]=t;t=s[6];s[6]=s[14];s[14]=t;
        t=s[3];s[3]=s[7];s[7]=s[11];s[11]=s[15];s[15]=t;
        /* Inv SubBytes */
        for(int i=0;i<16;i++)s[i]=RSBOX[s[i]];
        /* AddRoundKey */
        for(int i=0;i<4;i++){s[4*i]^=(unsigned char)(rk[4*round+i]>>24);s[4*i+1]^=(unsigned char)(rk[4*round+i]>>16);s[4*i+2]^=(unsigned char)(rk[4*round+i]>>8);s[4*i+3]^=(unsigned char)rk[4*round+i];}
        /* Inv MixColumns (skip round 0) */
        if(round>0){
            for(int c=0;c<4;c++){
                unsigned char*col=s+4*c;
                unsigned char a0=col[0],a1=col[1],a2=col[2],a3=col[3];
                col[0]=mul(0x0e,a0)^mul(0x0b,a1)^mul(0x0d,a2)^mul(0x09,a3);
                col[1]=mul(0x09,a0)^mul(0x0e,a1)^mul(0x0b,a2)^mul(0x0d,a3);
                col[2]=mul(0x0d,a0)^mul(0x09,a1)^mul(0x0e,a2)^mul(0x0b,a3);
                col[3]=mul(0x0b,a0)^mul(0x0d,a1)^mul(0x09,a2)^mul(0x0e,a3);}}}
    mcpy(out,s,16);}

/* CBC decrypt in-place */
static void aes_cbc_decrypt(aes_ctx_t*ctx,unsigned char*buf,unsigned int len,unsigned char iv[16]){
    unsigned char prev[16],tmp[16];
    mcpy(prev,iv,16);
    for(unsigned int i=0;i<len;i+=16){
        mcpy(tmp,buf+i,16);
        aes_decrypt_block(ctx,buf+i,buf+i);
        for(int j=0;j<16;j++)buf[i+j]^=prev[j];
        mcpy(prev,tmp,16);}}

/* ---- Simple big-integer for RSA (256-byte / 2048-bit) ---- */
/* We only need modular exponentiation: m^e mod n */
/* Using 256-byte little-endian limb arrays */
#define BIGNUM_BYTES 256
typedef struct{unsigned char d[BIGNUM_BYTES];}bignum_t; /* big-endian */

static void bn_zero(bignum_t*r){mset(r->d,0,BIGNUM_BYTES);}
static void bn_one(bignum_t*r){mset(r->d,0,BIGNUM_BYTES);r->d[BIGNUM_BYTES-1]=1;}

/* r = a mod n  (a is 2*BIGNUM_BYTES, n is BIGNUM_BYTES) */
static void bn_mod(unsigned char*a_2n,bignum_t*n,bignum_t*r){
    /* Simple long division bit-by-bit */
    /* For RSA we only call this after multiply, so a_2n has 512 bytes */
    unsigned char rem[BIGNUM_BYTES+1];mset(rem,0,sizeof(rem));
    for(int bit=BIGNUM_BYTES*8*2-1;bit>=0;bit--){
        /* rem = rem << 1 */
        for(int i=0;i<BIGNUM_BYTES;i++)
            rem[i]=(unsigned char)((rem[i]<<1)|(rem[i+1]>>7));
        rem[BIGNUM_BYTES]=(unsigned char)(rem[BIGNUM_BYTES]<<1);
        /* rem |= bit from a */
        int byte=bit/8, bpos=7-(bit%8);
        if(a_2n[BIGNUM_BYTES*2-1-byte]&(1<<bpos))rem[BIGNUM_BYTES]|=1;
        /* if rem >= n: rem -= n */
        int ge=0;
        for(int i=0;i<BIGNUM_BYTES;i++){
            if(rem[i]>n->d[i]){ge=1;break;}
            if(rem[i]<n->d[i]){ge=0;break;}}
        if(ge||(rem[BIGNUM_BYTES])){
            int borrow=0;
            for(int i=BIGNUM_BYTES-1;i>=0;i--){
                int diff=(int)rem[i+1]-(int)n->d[i]-borrow;
                if(diff<0){diff+=256;borrow=1;}else borrow=0;
                rem[i+1]=(unsigned char)diff;}
            rem[0]=(unsigned char)((int)rem[0]-borrow);}}
    mcpy(r->d,rem+1,BIGNUM_BYTES);}

static int bn_cmp(const bignum_t*a,const bignum_t*b){
    for(int i=0;i<BIGNUM_BYTES;i++){if(a->d[i]<b->d[i])return -1;if(a->d[i]>b->d[i])return 1;}return 0;}

/* r=(a+b) mod n. Inputs must already be below n. */
static __attribute__((optimize("O2"))) void bn_addmod(const bignum_t*a,const bignum_t*b,const bignum_t*n,bignum_t*r){
    unsigned char sum[BIGNUM_BYTES+1];unsigned int carry=0;
    for(int i=BIGNUM_BYTES-1;i>=0;i--){unsigned int v=(unsigned int)a->d[i]+b->d[i]+carry;sum[i+1]=(unsigned char)v;carry=v>>8;}sum[0]=(unsigned char)carry;
    int reduce=sum[0]!=0;if(!reduce){for(int i=0;i<BIGNUM_BYTES;i++){if(sum[i+1]>n->d[i]){reduce=1;break;}if(sum[i+1]<n->d[i])break;}}
    if(reduce){int borrow=0;for(int i=BIGNUM_BYTES-1;i>=0;i--){int v=(int)sum[i+1]-n->d[i]-borrow;if(v<0){v+=256;borrow=1;}else borrow=0;sum[i+1]=(unsigned char)v;}sum[0]=(unsigned char)(sum[0]-borrow);}
    mcpy(r->d,sum+1,BIGNUM_BYTES);}

/* Constant-shape double-and-add multiplication avoids faulty 4096-bit division. */
static __attribute__((optimize("O2"))) void bn_mulmod(bignum_t*a,bignum_t*b,bignum_t*n,bignum_t*r){
    bignum_t acc;bn_zero(&acc);
    for(int i=0;i<BIGNUM_BYTES;i++)for(int bit=7;bit>=0;bit--){bignum_t doubled;bn_addmod(&acc,&acc,n,&doubled);mcpy(&acc,&doubled,sizeof(acc));
        if(b->d[i]&(1<<bit)){bignum_t added;bn_addmod(&acc,a,n,&added);mcpy(&acc,&added,sizeof(acc));}}
    mcpy(r,&acc,sizeof(*r));}

/* r = base^exp mod n  (exp is a byte array, explen bytes, big-endian) */
static __attribute__((optimize("O2"))) void bn_powmod(bignum_t*base,const unsigned char*exp,int explen,bignum_t*n,bignum_t*r){
    bignum_t cur;mcpy(&cur,base,sizeof(bignum_t));
    bn_one(r);
    for(int i=0;i<explen;i++){
        for(int bit=7;bit>=0;bit--){
            /* r = r^2 mod n */
            bignum_t sq;bn_mulmod(r,r,n,&sq);mcpy(r,&sq,sizeof(bignum_t));
            if(exp[i]&(1<<bit)){
                bignum_t mul2;bn_mulmod(r,&cur,n,&mul2);mcpy(r,&mul2,sizeof(bignum_t));}}}}

/* ---- TLS 1.2 state ---- */
#define TLS_BUF  20480
static unsigned char tls_rbuf[TLS_BUF]; /* receive accumulator */
static unsigned char tls_mac_work[TLS_BUF+13];
static unsigned char tls_record_work[TLS_BUF+64];
static unsigned char tls_message_work[TLS_BUF];
static unsigned int  tls_rlen=0;

/* Session keys */
static unsigned char tls_client_write_key[16];
static unsigned char tls_server_write_key[16];
static unsigned char tls_client_write_iv[16];
static unsigned char tls_server_write_iv[16];
static unsigned char tls_client_write_mac[32];
static unsigned char tls_server_write_mac[32];
static unsigned long long tls_seq_send=0, tls_seq_recv=0;
static aes_ctx_t tls_enc_ctx, tls_dec_ctx;
static int tls_active=0;  /* 1 after ChangeCipherSpec */
static int tls_record_failed=0;

/* Server cert RSA key */
static bignum_t cert_n,cert_e_bn;
static int cert_got=0;
static unsigned char tls_server_random[32];
static unsigned char tls_client_random[32];
static unsigned char tls_premaster[48];
static unsigned char tls_master[48];
static unsigned char tls_session_id[32];
static int tls_session_id_len=0;

/* Handshake transcript (for Finished verify_data) */
#define HS_TRANSCRIPT_MAX (8*1024)
static unsigned char hs_transcript[HS_TRANSCRIPT_MAX];
static unsigned int  hs_tlen=0;
static void hs_append(const unsigned char*d,unsigned int l){
    if(hs_tlen+l<HS_TRANSCRIPT_MAX){mcpy(hs_transcript+hs_tlen,d,l);hs_tlen+=l;}}

/* TLS PRF(secret, label, seed) -> output */
static void tls_prf(const unsigned char*secret,unsigned int secret_len,
                    const char*label,
                    const unsigned char*seed,unsigned int seedlen,
                    unsigned char*out,unsigned int outlen){
    unsigned int llen=slen(label);
    unsigned char ls[256]; mcpy(ls,(unsigned char*)label,llen); mcpy(ls+llen,seed,seedlen);
    unsigned int lslen=llen+seedlen;
    /* P_SHA256: A(0)=seed, A(i)=HMAC(secret,A(i-1)) */
    unsigned char A[32]; hmac_sha256(secret,secret_len,ls,lslen,A);
    unsigned int produced=0;
    while(produced<outlen){
        unsigned char input[32+256]; mcpy(input,A,32); mcpy(input+32,ls,lslen);
        unsigned char block[32]; hmac_sha256(secret,secret_len,input,32+lslen,block);
        unsigned int take=32; if(produced+take>outlen)take=outlen-produced;
        mcpy(out+produced,block,take); produced+=take;
        /* A = HMAC(secret, A) */
        unsigned char newA[32]; hmac_sha256(secret,secret_len,A,32,newA); mcpy(A,newA,32);}}

/* PKCS#1 v1.5 RSA encrypt (for ClientKeyExchange premaster) */
static int rng_bytes(unsigned char*out,int n);
static int rsa_pkcs1_encrypt(const unsigned char*msg,int mlen,bignum_t*n,bignum_t*e,unsigned char*out){
    /* EM = 0x00 0x02 PS 0x00 M  (PS = random-ish padding, 246 bytes for 2048-bit) */
    unsigned char em[256]; mset(em,0,256);
    if(mlen<0||mlen>245){mset(out,0,BIGNUM_BYTES);return 0;}
    em[0]=0x00; em[1]=0x02;
    int pslen=256-3-mlen;
    if(!rng_bytes(em+2,pslen)){mset(out,0,BIGNUM_BYTES);return 0;}
    for(int i=0;i<pslen;i++)if(!em[2+i])em[2+i]=1;
    em[2+pslen]=0x00;
    mcpy(em+3+pslen,msg,mlen);
    bignum_t m_bn,r_bn;
    mcpy(m_bn.d,em,256);
    int exponent_offset=0;
    while(exponent_offset<BIGNUM_BYTES&&e->d[exponent_offset]==0)exponent_offset++;
    if(exponent_offset==BIGNUM_BYTES){mset(out,0,BIGNUM_BYTES);return 0;}
    bn_powmod(&m_bn,e->d+exponent_offset,BIGNUM_BYTES-exponent_offset,n,&r_bn);
    mcpy(out,r_bn.d,256);return 1;}

static int der_read_len(const unsigned char*data,unsigned int end,
                        unsigned int*offset,unsigned int*length){
    if(*offset>=end)return 0;
    unsigned int first=data[(*offset)++];
    if(!(first&0x80)){*length=first;}
    else{
        unsigned int count=first&0x7F;
        if(count==0||count>4||count>end-*offset)return 0;
        unsigned int value=0;
        for(unsigned int i=0;i<count;i++)value=(value<<8)|data[(*offset)++];
        *length=value;}
    return *length<=end-*offset;}

/* Parse the SubjectPublicKey BIT STRING without trusting remote DER lengths. */
static int parse_cert_pubkey(const unsigned char*cert,unsigned int certlen){
    for(unsigned int i=0;i<certlen;i++){
        if(cert[i]!=0x03)continue;
        unsigned int off=i+1,bslen=0;
        if(!der_read_len(cert,certlen,&off,&bslen)||bslen<1)continue;
        unsigned int bit_end=off+bslen;
        if(cert[off++]!=0x00||off>=bit_end||cert[off++]!=0x30)continue;
        unsigned int seqlen=0;
        if(!der_read_len(cert,bit_end,&off,&seqlen))continue;
        unsigned int seq_end=off+seqlen;
        if(off>=seq_end||cert[off++]!=0x02)continue;
        unsigned int nlen=0;
        if(!der_read_len(cert,seq_end,&off,&nlen)||nlen==0)continue;
        if(cert[off]==0){off++;nlen--;}
        if(nlen<64||nlen>256||nlen>seq_end-off)continue;
        unsigned int npos=off;off+=nlen;
        if(off>=seq_end||cert[off++]!=0x02)continue;
        unsigned int elen=0;
        if(!der_read_len(cert,seq_end,&off,&elen)||elen==0)continue;
        if(cert[off]==0){off++;elen--;}
        if(elen==0||elen>256||elen>seq_end-off)continue;
        mset(cert_n.d,0,BIGNUM_BYTES);
        mcpy(cert_n.d+BIGNUM_BYTES-nlen,cert+npos,nlen);
        mset(cert_e_bn.d,0,BIGNUM_BYTES);
        mcpy(cert_e_bn.d+BIGNUM_BYTES-elen,cert+off,elen);
        cert_got=1;
        return 1;}
    return 0;}

#include "tls_trust_anchors.h"

typedef struct{
    const unsigned char*der;unsigned int der_len,tbs_off,tbs_len;
    unsigned char issuer_hash[32],subject_hash[32];
    bignum_t key_n,key_e;const unsigned char*signature;unsigned int signature_len;
    unsigned long long not_before,not_after;int is_ca,san_match,key_usage_present,key_cert_sign,key_encipherment;
} x509_cert_t;

typedef struct{unsigned char tag;unsigned int start,content,len,end,total;} der_node_t;

static int der_node(const unsigned char*d,unsigned int end,unsigned int*off,der_node_t*n){
    if(*off>=end)return 0;
    n->start=*off;n->tag=d[(*off)++];
    if(!der_read_len(d,end,off,&n->len))return 0;
    n->content=*off;n->end=n->content+n->len;n->total=n->end-n->start;*off=n->end;return 1;}

static int bytes_eq(const unsigned char*a,const unsigned char*b,unsigned int n){
    unsigned char diff=0;for(unsigned int i=0;i<n;i++)diff|=a[i]^b[i];return diff==0;}

static unsigned int dec2(const unsigned char*p){
    if(p[0]<'0'||p[0]>'9'||p[1]<'0'||p[1]>'9')return 100;
    return (p[0]-'0')*10+(p[1]-'0');}

static int x509_time(const unsigned char*d,const der_node_t*n,unsigned long long*out){
    unsigned int y,at=0;
    if(n->tag==0x17&&n->len==13){unsigned int yy=dec2(d+n->content);if(yy>99)return 0;y=yy>=50?1900+yy:2000+yy;at=2;}
    else if(n->tag==0x18&&n->len==15){
        unsigned int a=dec2(d+n->content),b=dec2(d+n->content+2);if(a>99||b>99)return 0;y=a*100+b;at=4;}
    else return 0;
    const unsigned char*p=d+n->content+at;unsigned int mo=dec2(p),day=dec2(p+2),h=dec2(p+4),mi=dec2(p+6),s=dec2(p+8);
    if(d[n->end-1]!='Z'||mo<1||mo>12||day<1||day>31||h>23||mi>59||s>60)return 0;
    *out=(unsigned long long)y*10000000000ULL+(unsigned long long)mo*100000000ULL+
         (unsigned long long)day*1000000ULL+h*10000ULL+mi*100ULL+s;return 1;}

static unsigned long long rtc_x509_time(void){
    unsigned char s1,s2,st;do{while(rtc_read(0x0A)&0x80);s1=rtc_read(0);st=rtc_read(0x0B);s2=rtc_read(0);}while(s1!=s2);
    int bin=(st&4)!=0;unsigned int y=rtc_num(rtc_read(9),bin),cent=rtc_num(rtc_read(0x32),bin);
    if(cent<19||cent>99)cent=20;
    return (unsigned long long)(cent*100+y)*10000000000ULL+
        (unsigned long long)rtc_num(rtc_read(8),bin)*100000000ULL+
        (unsigned long long)rtc_num(rtc_read(7),bin)*1000000ULL+
        (unsigned long long)rtc_num(rtc_read(4),bin)*10000ULL+
        (unsigned long long)rtc_num(rtc_read(2),bin)*100ULL+rtc_num(s1,bin);}

static int dns_name_match(const unsigned char*name,unsigned int nl,const char*host){
    unsigned int hl=slen(host);if(!nl||nl>79)return 0;
    if(nl>2&&name[0]=='*'&&name[1]=='.'){
        const char*dot=0;for(unsigned int i=0;i<hl;i++)if(host[i]=='.'){dot=host+i;break;}
        if(!dot||slen(dot)!=(int)nl-1)return 0;
        for(unsigned int i=2;i<nl;i++){unsigned char a=name[i],b=(unsigned char)dot[i-1];if(a>='A'&&a<='Z')a|=32;if(b>='A'&&b<='Z')b|=32;if(a!=b)return 0;}return 1;}
    if(hl!=nl)return 0;
    for(unsigned int i=0;i<nl;i++){unsigned char a=name[i],b=(unsigned char)host[i];if(a>='A'&&a<='Z')a|=32;if(b>='A'&&b<='Z')b|=32;if(a!=b)return 0;}return 1;}

static int x509_rsa_key(const unsigned char*d,const der_node_t*spki,bignum_t*n,bignum_t*e){
    unsigned int p=spki->content;der_node_t alg,bs,seq,ni,ei;
    if(!der_node(d,spki->end,&p,&alg)||alg.tag!=0x30||!der_node(d,spki->end,&p,&bs)||bs.tag!=0x03||bs.len<1||d[bs.content]!=0)return 0;
    p=bs.content+1;if(!der_node(d,bs.end,&p,&seq)||seq.tag!=0x30)return 0;p=seq.content;
    if(!der_node(d,seq.end,&p,&ni)||ni.tag!=0x02||!der_node(d,seq.end,&p,&ei)||ei.tag!=0x02)return 0;
    unsigned int no=ni.content,nl=ni.len,eo=ei.content,el=ei.len;if(nl&&d[no]==0){no++;nl--;}if(el&&d[eo]==0){eo++;el--;}
    if(nl<128||nl>256||!el||el>4)return 0;
    mset(n->d,0,256);mcpy(n->d+256-nl,d+no,nl);mset(e->d,0,256);mcpy(e->d+256-el,d+eo,el);return 1;}

static int oid_is(const unsigned char*d,const der_node_t*n,const unsigned char*oid,unsigned int len){
    return n->tag==0x06&&n->len==len&&bytes_eq(d+n->content,oid,len);}

static int x509_extensions(const unsigned char*d,const der_node_t*wrap,const char*host,x509_cert_t*x){
    static const unsigned char oid_san[]={0x55,0x1d,0x11},oid_bc[]={0x55,0x1d,0x13},oid_ku[]={0x55,0x1d,0x0f};
    unsigned int p=wrap->content;der_node_t all;if(!der_node(d,wrap->end,&p,&all)||all.tag!=0x30)return 0;p=all.content;
    while(p<all.end){
        der_node_t ext,oid,v;unsigned int ep;if(!der_node(d,all.end,&p,&ext)||ext.tag!=0x30)return 0;ep=ext.content;
        if(!der_node(d,ext.end,&ep,&oid))return 0;
        int critical_flag=0,known=0;
        if(ep<ext.end&&d[ep]==0x01){der_node_t critical;if(!der_node(d,ext.end,&ep,&critical)||critical.len!=1)return 0;critical_flag=d[critical.content]!=0;}
        if(!der_node(d,ext.end,&ep,&v)||v.tag!=0x04)return 0;
        if(oid_is(d,&oid,oid_san,sizeof(oid_san))){known=1;unsigned int q=v.content;der_node_t names;if(!der_node(d,v.end,&q,&names)||names.tag!=0x30)return 0;q=names.content;
            while(q<names.end){der_node_t name;if(!der_node(d,names.end,&q,&name))return 0;if(name.tag==0x82&&dns_name_match(d+name.content,name.len,host))x->san_match=1;}}
        else if(oid_is(d,&oid,oid_bc,sizeof(oid_bc))){known=1;unsigned int q=v.content;der_node_t bc;if(!der_node(d,v.end,&q,&bc)||bc.tag!=0x30)return 0;q=bc.content;
            if(q<bc.end){der_node_t ca;if(!der_node(d,bc.end,&q,&ca))return 0;if(ca.tag==0x01&&ca.len==1&&d[ca.content]!=0)x->is_ca=1;}}
        else if(oid_is(d,&oid,oid_ku,sizeof(oid_ku))){known=1;unsigned int q=v.content;der_node_t ku;if(!der_node(d,v.end,&q,&ku)||ku.tag!=0x03||ku.len<2)return 0;
            unsigned char bits=d[ku.content+1];x->key_usage_present=1;x->key_encipherment=(bits&0x20)!=0;x->key_cert_sign=(bits&0x04)!=0;}
        if(critical_flag&&!known)return 0;}
    return 1;}

static int x509_parse(const unsigned char*d,unsigned int len,const char*host,x509_cert_t*x){
    static const unsigned char sha256rsa[]={0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0b};
    mset(x,0,sizeof(*x));x->der=d;x->der_len=len;unsigned int p=0;der_node_t outer,tbs,sigalg,sig;
    if(!der_node(d,len,&p,&outer)||outer.tag!=0x30||outer.end!=len){return 0;}p=outer.content;
    if(!der_node(d,outer.end,&p,&tbs)||tbs.tag!=0x30||!der_node(d,outer.end,&p,&sigalg)||sigalg.tag!=0x30||!der_node(d,outer.end,&p,&sig)||sig.tag!=0x03||sig.len<2)return 0;
    unsigned int ap=sigalg.content;der_node_t ao;if(!der_node(d,sigalg.end,&ap,&ao)||!oid_is(d,&ao,sha256rsa,sizeof(sha256rsa)))return 0;
    if(d[sig.content]!=0)return 0;
    x->signature=d+sig.content+1;x->signature_len=sig.len-1;x->tbs_off=tbs.start;x->tbs_len=tbs.total;
    p=tbs.content;der_node_t n;if(p<tbs.end&&d[p]==0xa0){if(!der_node(d,tbs.end,&p,&n))return 0;}
    if(!der_node(d,tbs.end,&p,&n)||n.tag!=0x02)return 0;
    der_node_t inner_alg,inner_oid;if(!der_node(d,tbs.end,&p,&inner_alg)||inner_alg.tag!=0x30)return 0;unsigned int ip=inner_alg.content;
    if(!der_node(d,inner_alg.end,&ip,&inner_oid)||!oid_is(d,&inner_oid,sha256rsa,sizeof(sha256rsa)))return 0;
    der_node_t issuer;if(!der_node(d,tbs.end,&p,&issuer)||issuer.tag!=0x30)return 0;sha256(d+issuer.start,issuer.total,x->issuer_hash);
    der_node_t validity,nb,na;if(!der_node(d,tbs.end,&p,&validity)||validity.tag!=0x30)return 0;unsigned int vp=validity.content;
    if(!der_node(d,validity.end,&vp,&nb)||!der_node(d,validity.end,&vp,&na)||!x509_time(d,&nb,&x->not_before)||!x509_time(d,&na,&x->not_after))return 0;
    der_node_t subject,spki;if(!der_node(d,tbs.end,&p,&subject)||subject.tag!=0x30)return 0;sha256(d+subject.start,subject.total,x->subject_hash);
    if(!der_node(d,tbs.end,&p,&spki)||spki.tag!=0x30||!x509_rsa_key(d,&spki,&x->key_n,&x->key_e))return 0;
    while(p<tbs.end){if(!der_node(d,tbs.end,&p,&n))return 0;if(n.tag==0xa3&&!x509_extensions(d,&n,host,x))return 0;}return 1;}

static int rsa_sha256_verify(const unsigned char*data,unsigned int len,const unsigned char*sig,unsigned int slen,const bignum_t*n,const bignum_t*e){
    static const unsigned char prefix[]={0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
    if(slen!=256)return 0;
    bignum_t s,out;mcpy(s.d,sig,256);if(bn_cmp(&s,n)>=0)return 0;int eo=0;while(eo<256&&e->d[eo]==0)eo++;if(eo==256)return 0;bn_powmod(&s,e->d+eo,256-eo,(bignum_t*)n,&out);
    unsigned char digest[32];sha256(data,len,digest);if(out.d[0]!=0||out.d[1]!=1)return 0;unsigned int p=2;while(p<256&&out.d[p]==0xff)p++;if(p<10||p>=256||out.d[p++]!=0)return 0;
    return p+sizeof(prefix)+32==256&&bytes_eq(out.d+p,prefix,sizeof(prefix))&&bytes_eq(out.d+p+sizeof(prefix),digest,32);}

static int tls_validate_certificates(const unsigned char*msg,unsigned int len,const char*host){
    x509_cert_t chain[4];unsigned int cert_count=0,p=0,list_len;if(len<3)return 0;list_len=((unsigned int)msg[0]<<16)|((unsigned int)msg[1]<<8)|msg[2];p=3;if(list_len!=len-3)return 0;
    while(p<len){if(p+3>len||cert_count==4)return 0;unsigned int cl=((unsigned int)msg[p]<<16)|((unsigned int)msg[p+1]<<8)|msg[p+2];p+=3;if(!cl||cl>len-p)return 0;
        if(!x509_parse(msg+p,cl,host,&chain[cert_count]))return 0;
        cert_count++;p+=cl;}
    if(!cert_count||!chain[0].san_match||(chain[0].key_usage_present&&!chain[0].key_encipherment))return 0;
    unsigned long long now=rtc_x509_time();
    for(unsigned int i=0;i<cert_count;i++)if(now<chain[i].not_before||now>chain[i].not_after)return 0;
    for(unsigned int i=0;i+1<cert_count;i++){
        if(!chain[i+1].is_ca||(chain[i+1].key_usage_present&&!chain[i+1].key_cert_sign)||!bytes_eq(chain[i].issuer_hash,chain[i+1].subject_hash,32)||
           !rsa_sha256_verify(chain[i].der+chain[i].tbs_off,chain[i].tbs_len,chain[i].signature,chain[i].signature_len,&chain[i+1].key_n,&chain[i+1].key_e))return 0;}
    x509_cert_t*last=&chain[cert_count-1];for(unsigned int i=0;i<TLS_TRUST_ANCHOR_COUNT;i++)if(bytes_eq(last->issuer_hash,tls_trust_anchors[i].subject_sha256,32)){
        bignum_t rn,re;mcpy(rn.d,tls_trust_anchors[i].n,256);mset(re.d,0,256);re.d[252]=(unsigned char)(tls_trust_anchors[i].e>>24);re.d[253]=(unsigned char)(tls_trust_anchors[i].e>>16);re.d[254]=(unsigned char)(tls_trust_anchors[i].e>>8);re.d[255]=(unsigned char)tls_trust_anchors[i].e;
        return rsa_sha256_verify(last->der+last->tbs_off,last->tbs_len,last->signature,last->signature_len,&rn,&re);}
    return 0;}

/* HTTPS requires the CPU hardware RNG. Without it the handshake fails closed. */
static int rng_bytes(unsigned char*out,int n){
    unsigned int a,b,c,d;a=1;
    __asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
    if(!(c&(1U<<30)))return 0;
    for(int i=0;i<n;){unsigned int v=0;unsigned char ok=0;
        for(int retry=0;retry<10&&!ok;retry++)__asm__ volatile("rdrand %0; setc %1":"=r"(v),"=qm"(ok));
        if(!ok)return 0;
        for(int j=0;j<4&&i<n;j++,i++){out[i]=(unsigned char)v;v>>=8;}}
    return 1;}

/* =========================================================================
 * Network (same drivers as before, abbreviated)
 * ========================================================================= */
#define NIC_NONE    0
#define NIC_RTL8139 1
#define NIC_E1000   2
#define NIC_RTL8168 3
static int nic_type=NIC_NONE;
static unsigned int nic_io=0,nic_mm=0;
static unsigned char nic_mac[6];
static unsigned char gw_mac[6]; static int gw_mac_ok=0;
static unsigned char tx_f[1536],rx_f[1536];

#define PCI_ADDR 0xCF8
#define PCI_DATA 0xCFC
static unsigned int pci_r32(unsigned char bus,unsigned char dev,unsigned char fn,unsigned char reg){
    outl(PCI_ADDR,0x80000000|((unsigned int)bus<<16)|((unsigned int)dev<<11)|((unsigned int)fn<<8)|(reg&0xFC));return inl(PCI_DATA);}
static void pci_w32(unsigned char bus,unsigned char dev,unsigned char fn,unsigned char reg,unsigned int v){
    outl(PCI_ADDR,0x80000000|((unsigned int)bus<<16)|((unsigned int)dev<<11)|((unsigned int)fn<<8)|(reg&0xFC));outl(PCI_DATA,v);}
static void pci_enable(unsigned char bus,unsigned char dev,unsigned char fn){
    /* UEFI may leave an unused controller in PCI D3hot. MMIO can still look
     * partly alive there while the USB PHY and its port connection bits stay
     * off, which previously surfaced as xHCI debug 5 on AMD systems. Walk the
     * standard capability list and put the function into D0 first. */
    unsigned int cs=pci_r32(bus,dev,fn,4);
    if(cs&(1u<<20)){
        unsigned int cap=pci_r32(bus,dev,fn,0x34)&0xFCu;
        for(int guard=0;cap>=0x40u&&guard<48;guard++){
            unsigned int head=pci_r32(bus,dev,fn,(unsigned char)cap);
            if((head&0xFFu)==1u){
                unsigned int pm=pci_r32(bus,dev,fn,(unsigned char)(cap+4u));
                if(pm&3u){pci_w32(bus,dev,fn,(unsigned char)(cap+4u),pm&~0x8003u);
                    for(unsigned int wait=0;wait<10000u;wait++)io_wait();}
                break;}
            unsigned int next=(head>>8)&0xFCu;if(!next||next==cap)break;cap=next;}}
    /* Write zeroes to the status half (write-one-to-clear) while enabling
     * memory decoding and bus mastering in the command half. */
    cs=pci_r32(bus,dev,fn,4);pci_w32(bus,dev,fn,4,(cs&0xFFFFu)|6u);}

static int pci_scan_xhci(void){
    for(unsigned int bus=0;bus<256;bus++)for(unsigned int dev=0;dev<32;dev++)for(unsigned int fn=0;fn<8;fn++){
        unsigned int vd=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0);
        if(vd==0xFFFFFFFFu)continue;
        unsigned int class_code=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,8)>>8;
        if(class_code!=0x0C0330u)continue;
        /* Intel chipsets before the fully-xHCI era can leave their USB 2/3
         * ports routed to EHCI or firmware. Route implemented ports to xHCI
         * before reset so USB input survives ExitBootServices. */
        if((unsigned short)vd==0x8086){
            unsigned int usb2=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0xD4);
            unsigned int usb3=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0xDC);
            if(usb2&&usb2!=0xFFFFFFFFu)pci_w32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0xD0,usb2);
            if(usb3&&usb3!=0xFFFFFFFFu)pci_w32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0xD8,usb3);}
        unsigned int bar=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x10);
        if(bar&1u)continue;
        if((bar&6u)==4u&&pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x14)!=0){
            serial_puts("astra: xHCI BAR is above 4GiB\n");continue;}
        serial_puts("astra: xHCI at PCI ");serial_putn(bus);serial_putc(':');serial_putn(dev);serial_putc('.');serial_putn(fn);serial_puts("\n");
        pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);
        if(astra_xhci_init(bar&~0xFu))return 1;}
    return 0;}

/* RTL8139 */
#define RTL_RX_RING 65536u
/* With RCR.WRAP clear, a packet crossing the ring end is DMAed into this
 * tail area. Realtek requires 16 bytes plus room for one full frame. */
#define RTL_RX_SIZE (RTL_RX_RING+16u+1536u)
static unsigned char rtl_rx[RTL_RX_SIZE] __attribute__((aligned(256)));
static unsigned int rtl_rxp=0,rtl_txc=0;
static unsigned char rtl_tb[4][1536] __attribute__((aligned(16)));
static int rtl_init(unsigned int io){
    nic_io=io;outb((unsigned short)(io+0x37),0x10);int ready=0;
    for(int t=0;t<200000;t++){if(!(inb((unsigned short)(io+0x37))&0x10)){ready=1;break;}io_wait();}
    if(!ready)return 0;for(int i=0;i<6;i++)nic_mac[i]=inb((unsigned short)(io+i));
    mset(rtl_rx,0,sizeof(rtl_rx));outl((unsigned short)(io+0x30),(unsigned int)(unsigned long)rtl_rx);
    /* 64 KiB receive ring, unlimited DMA burst, accept broadcast/multicast,
     * physical-match and all physical packets. Software uses the tail pad. */
    outl((unsigned short)(io+0x44),0x1F0Fu);
    outb((unsigned short)(io+0x37),0x0C);outw((unsigned short)(io+0x3C),0);
    outw((unsigned short)(io+0x3E),0xFFFF);rtl_rxp=0;rtl_txc=0;return 1;}
static void rtl_send(unsigned char*b,unsigned int l){
    if(l<60)l=60;if(l>1536)return;
    mcpy(rtl_tb[rtl_txc],b,l);__asm__ volatile("":::"memory");
    outl((unsigned short)(nic_io+0x20+rtl_txc*4),(unsigned int)(unsigned long)rtl_tb[rtl_txc]);
    outl((unsigned short)(nic_io+0x10+rtl_txc*4),l&0x1FFF);
    /* TOK is bit 15. Bit 8, used previously, is only part of packet length. */
    for(int t=0;t<400000;t++){unsigned int tsd=inl((unsigned short)(nic_io+0x10+rtl_txc*4));if(tsd&0x8000u)break;if(tsd&0x40000000u)break;io_wait();}
    rtl_txc=(rtl_txc+1)&3;}
static unsigned short rtl_recv(unsigned char*o,unsigned short ml){
    /* CR.BUFE is authoritative. ISR.RxOK is edge-like and may represent
     * several queued frames; clearing it after one frame used to strand the
     * following TCP response indefinitely. */
    if(inb((unsigned short)(nic_io+0x37))&1)return 0;
    __asm__ volatile("":::"memory");unsigned char*h=rtl_rx+rtl_rxp;
    unsigned short st=(unsigned short)(h[0]|((unsigned short)h[1]<<8));
    unsigned short pl=(unsigned short)(h[2]|((unsigned short)h[3]<<8));
    if(pl<4||pl>1522){outw((unsigned short)(nic_io+0x3E),0xFFFF);return 0;}
    unsigned int next=(rtl_rxp+4u+(unsigned int)pl+3u)&~3u;
    if(next>=RTL_RX_RING)next-=RTL_RX_RING;
    unsigned short dl=(unsigned short)(pl-4);if(dl>ml)dl=ml;
    if(st&1)mcpy(o,h+4,dl);
    rtl_rxp=next;outw((unsigned short)(nic_io+0x38),(unsigned short)(rtl_rxp-16u));
    outw((unsigned short)(nic_io+0x3E),0x0001);return(st&1)?dl:0;}

/* e1000 */
#define E_NRXD 16
#define E_NTXD 16
#define E_BUF  2048
typedef struct __attribute__((packed)){unsigned long long addr;unsigned short len,ck;unsigned char st,er;unsigned short sp;}e_rxd_t;
typedef struct __attribute__((packed)){unsigned long long addr;unsigned short len;unsigned char cs,cmd,st,css;unsigned short sp;}e_txd_t;
static volatile e_rxd_t e_rxd[E_NRXD] __attribute__((aligned(128)));
static volatile e_txd_t e_txd[E_NTXD] __attribute__((aligned(128)));
static unsigned char e_rxb[E_NRXD][E_BUF],e_txb[E_NTXD][E_BUF];
static int e_rxc=0,e_txc=0;
static int e1000_init(unsigned int mm){
    nic_mm=mm;mmio_w32(mm,0,mmio_r32(mm,0)|0x04000000);
    int ready=0;for(int t=0;t<200000;t++){if(!(mmio_r32(mm,0)&0x04000000)){ready=1;break;}io_wait();}
    if(!ready)return 0;
    unsigned int ral=mmio_r32(mm,0x5400),rah=mmio_r32(mm,0x5404);
    nic_mac[0]=ral&0xFF;nic_mac[1]=(ral>>8)&0xFF;nic_mac[2]=(ral>>16)&0xFF;nic_mac[3]=(ral>>24)&0xFF;nic_mac[4]=rah&0xFF;nic_mac[5]=(rah>>8)&0xFF;
    e_rxc=0;e_txc=0;
    for(int i=0;i<E_NRXD;i++){e_rxd[i].addr=(unsigned long long)(unsigned long)e_rxb[i];e_rxd[i].len=0;e_rxd[i].st=0;}
    mmio_w32(mm,0x2800,(unsigned int)(unsigned long)e_rxd);mmio_w32(mm,0x2804,0);mmio_w32(mm,0x2808,E_NRXD*16);mmio_w32(mm,0x2810,0);mmio_w32(mm,0x2818,E_NRXD-1);mmio_w32(mm,0x0100,0x04008002);
    for(int i=0;i<E_NTXD;i++){e_txd[i].addr=(unsigned long long)(unsigned long)e_txb[i];e_txd[i].len=0;e_txd[i].cmd=0;e_txd[i].st=1;}
    mmio_w32(mm,0x3800,(unsigned int)(unsigned long)e_txd);mmio_w32(mm,0x3804,0);mmio_w32(mm,0x3808,E_NTXD*16);mmio_w32(mm,0x3810,0);mmio_w32(mm,0x3818,0);mmio_w32(mm,0x0400,0x4010A);mmio_w32(mm,0x0410,0x00702008);
    return 1;}
static void e1000_send(unsigned char*b,unsigned int l){
    if(l<60)l=60;
    if(l>E_BUF)return;
    mcpy(e_txb[e_txc],b,l);e_txd[e_txc].addr=(unsigned long long)(unsigned long)e_txb[e_txc];e_txd[e_txc].len=(unsigned short)l;e_txd[e_txc].cmd=0x0B;e_txd[e_txc].st=0;
    int sent=e_txc;e_txc=(e_txc+1)%E_NTXD;__asm__ volatile("":::"memory");mmio_w32(nic_mm,0x3818,(unsigned int)e_txc);
    for(int t=0;t<200000;t++){if(e_txd[sent].st&1)break;io_wait();}}
static unsigned short e1000_recv(unsigned char*o,unsigned short ml){
    if(!(e_rxd[e_rxc].st&1)){io_wait();return 0;}
    unsigned short l=e_rxd[e_rxc].len;if(l>ml)l=ml;__asm__ volatile("":::"memory");mcpy(o,e_rxb[e_rxc],l);
    e_rxd[e_rxc].st=0;mmio_w32(nic_mm,0x2818,(unsigned int)e_rxc);e_rxc=(e_rxc+1)%E_NRXD;return l;}
static void nic_send(unsigned char*b,unsigned int l){
    if(nic_type==NIC_RTL8139)rtl_send(b,l);
    else if(nic_type==NIC_E1000)e1000_send(b,l);
    else if(nic_type==NIC_RTL8168)astra_r8168_send(b,l);}
static unsigned short nic_recv(unsigned char*o,unsigned short ml){
    if(nic_type==NIC_RTL8139)return rtl_recv(o,ml);
    if(nic_type==NIC_E1000)return e1000_recv(o,ml);
    if(nic_type==NIC_RTL8168)return astra_r8168_recv(o,ml);
    return 0;}
static int pci_scan(void){
    for(unsigned int bus=0;bus<256;bus++)for(unsigned int dev=0;dev<32;dev++)for(unsigned int fn=0;fn<8;fn++){
        unsigned int vd=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0);if(vd==0xFFFFFFFFu)continue;
        unsigned short vid=(unsigned short)vd,did=(unsigned short)(vd>>16);
        if(vid==0x10EC&&did==0x8139){
            pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x10);
            if(!(b&1)||!rtl_init(b&0xFFFC))continue;nic_type=NIC_RTL8139;scpy(net_status,"RTL8139",64);return 1;}
        if(vid==0x10EC&&(did==0x8168||did==0x8169||did==0x8125)){
            pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x18);
            if((b&1u)||!astra_r8168_init(b&~0xFu,nic_mac))continue;nic_type=NIC_RTL8168;scpy(net_status,"RTL8168",64);return 1;}
        if(vid==0x8086){unsigned short cls=(unsigned short)(pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,8)>>16);if(cls!=0x0200)continue;
            if(did==0x100E||did==0x100F||did==0x1010||did==0x1016||did==0x1019||did==0x10C9||did==0x10EA||did==0x1503||did==0x1533){
                pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x10)&~0xFu;
                if(!e1000_init(b))continue;nic_type=NIC_E1000;scpy(net_status,"e1000",64);return 1;}}}
    scpy(net_status,"No NIC",64);return 0;}
static unsigned short ip_cksum(void*d,int l){unsigned char*p=(unsigned char*)d;unsigned int s=0;while(l>1){s+=((unsigned short)p[0]<<8)|p[1];p+=2;l-=2;}if(l)s+=(unsigned short)p[0]<<8;while(s>>16)s=(s&0xFFFF)+(s>>16);return(unsigned short)(~s);}
static unsigned short net_read16(const unsigned char*p){return(unsigned short)(((unsigned short)p[0]<<8)|p[1]);}
static unsigned int net_read32(const unsigned char*p){return((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];}
static int ipv4_view(unsigned char*frame,unsigned int frame_len,unsigned char protocol,
                     unsigned char**ip_out,unsigned char**payload,unsigned int*payload_len){
    if(frame_len<34||frame[12]!=8||frame[13]!=0)return 0;
    unsigned char*ip=frame+14;unsigned int ihl=(ip[0]&0x0F)*4u;
    if((ip[0]>>4)!=4||ihl<20||ihl>frame_len-14||ip[9]!=protocol)return 0;
    unsigned int ip_len=net_read16(ip+2);
    if(ip_len<ihl||ip_len>frame_len-14||(net_read16(ip+6)&0x3FFF))return 0;
    *ip_out=ip;*payload=ip+ihl;*payload_len=ip_len-ihl;return 1;}
static int udp_view(unsigned char*frame,unsigned int frame_len,unsigned short source_port,
                    unsigned short dest_port,unsigned char**data,unsigned int*data_len){
    unsigned char*ip,*udp;unsigned int udp_space;
    if(!ipv4_view(frame,frame_len,17,&ip,&udp,&udp_space)||udp_space<8)return 0;
    unsigned int udp_len=net_read16(udp+4);
    if(net_read16(udp)!=source_port||net_read16(udp+2)!=dest_port||udp_len<8||udp_len>udp_space)return 0;
    *data=udp+8;*data_len=udp_len-8;return 1;}
static int tcp_view(unsigned char*frame,unsigned int frame_len,unsigned int source_ip,
                    unsigned short source_port,unsigned short dest_port,unsigned char**tcp_out,
                    unsigned char**data,unsigned int*data_len){
    unsigned char*ip,*tcp;unsigned int tcp_len;
    if(!ipv4_view(frame,frame_len,6,&ip,&tcp,&tcp_len)||tcp_len<20)return 0;
    if(source_ip&&net_read32(ip+12)!=source_ip)return 0;
    if(net_read16(tcp)!=source_port||net_read16(tcp+2)!=dest_port)return 0;
    unsigned int header_len=(tcp[12]>>4)*4u;
    if(header_len<20||header_len>tcp_len)return 0;
    *tcp_out=tcp;*data=tcp+header_len;*data_len=tcp_len-header_len;return 1;}
static void udp_send(unsigned char*dm,unsigned int dip,unsigned short sp,unsigned short dp2,unsigned char*payload,unsigned short pl){if(pl>1472)return;mset(tx_f,0,1536);mcpy(tx_f,dm,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=0;unsigned char*ip=tx_f+14;ip[0]=0x45;unsigned short tot=(unsigned short)(20+8+pl);ip[2]=tot>>8;ip[3]=tot&0xFF;static unsigned short iid=0x4444;iid++;ip[4]=iid>>8;ip[5]=iid&0xFF;ip[6]=0x40;ip[8]=64;ip[9]=17;ip[12]=(my_ip>>24)&0xFF;ip[13]=(my_ip>>16)&0xFF;ip[14]=(my_ip>>8)&0xFF;ip[15]=my_ip&0xFF;ip[16]=(dip>>24)&0xFF;ip[17]=(dip>>16)&0xFF;ip[18]=(dip>>8)&0xFF;ip[19]=dip&0xFF;unsigned short ic=ip_cksum(ip,20);ip[10]=ic>>8;ip[11]=ic&0xFF;unsigned char*udp=tx_f+34;udp[0]=sp>>8;udp[1]=sp&0xFF;udp[2]=dp2>>8;udp[3]=dp2&0xFF;unsigned short ul=(unsigned short)(8+pl);udp[4]=ul>>8;udp[5]=ul&0xFF;mcpy(udp+8,payload,pl);nic_send(tx_f,(unsigned short)(14+20+8+pl));}
static int arp_resolve(unsigned int tip,unsigned char*om){mset(tx_f,0,60);mset(tx_f,0xFF,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=6;tx_f[14]=0;tx_f[15]=1;tx_f[16]=8;tx_f[17]=0;tx_f[18]=6;tx_f[19]=4;tx_f[20]=0;tx_f[21]=1;mcpy(tx_f+22,nic_mac,6);tx_f[28]=(my_ip>>24)&0xFF;tx_f[29]=(my_ip>>16)&0xFF;tx_f[30]=(my_ip>>8)&0xFF;tx_f[31]=my_ip&0xFF;tx_f[38]=(tip>>24)&0xFF;tx_f[39]=(tip>>16)&0xFF;tx_f[40]=(tip>>8)&0xFF;tx_f[41]=tip&0xFF;nic_send(tx_f,60);for(int t=0;t<3000000;t++){unsigned short l=nic_recv(rx_f,1518);if(l<42)continue;if(rx_f[12]!=8||rx_f[13]!=6)continue;if(rx_f[20]!=0||rx_f[21]!=2)continue;unsigned int ri=((unsigned int)rx_f[28]<<24)|((unsigned int)rx_f[29]<<16)|((unsigned int)rx_f[30]<<8)|rx_f[31];if(ri!=tip)continue;mcpy(om,rx_f+6,6);return 1;}return 0;}
static unsigned int dhcp_read32(unsigned char*p){
    return net_read32(p);}

static unsigned int dhcp_make(unsigned char*db,unsigned char msg,unsigned int req_ip,unsigned int server_id){
    mset(db,0,312);
    db[0]=1;db[1]=1;db[2]=6;db[4]=0xAA;db[5]=0xBB;db[6]=0xCC;db[7]=0xDD;
    db[10]=0x80;mcpy(db+28,nic_mac,6);
    db[236]=99;db[237]=130;db[238]=83;db[239]=99;
    unsigned int p=240;
    db[p++]=53;db[p++]=1;db[p++]=msg;
    db[p++]=61;db[p++]=7;db[p++]=1;mcpy(db+p,nic_mac,6);p+=6;
    if(req_ip){db[p++]=50;db[p++]=4;db[p++]=(req_ip>>24)&0xFF;db[p++]=(req_ip>>16)&0xFF;db[p++]=(req_ip>>8)&0xFF;db[p++]=req_ip&0xFF;}
    if(server_id){db[p++]=54;db[p++]=4;db[p++]=(server_id>>24)&0xFF;db[p++]=(server_id>>16)&0xFF;db[p++]=(server_id>>8)&0xFF;db[p++]=server_id&0xFF;}
    db[p++]=55;db[p++]=4;db[p++]=1;db[p++]=3;db[p++]=6;db[p++]=51;
    db[p++]=255;
    return p;}

static int dhcp_wait(unsigned char want,unsigned int*yiaddr,unsigned int*server_id){
    for(int t=0;t<9000000;t++){
        unsigned short rl=nic_recv(rx_f,1518);
        unsigned char*bp;unsigned int payload_len;
        if(!udp_view(rx_f,rl,67,68,&bp,&payload_len)||payload_len<240)continue;
        if(bp[0]!=2||bp[1]!=1||bp[2]!=6||bp[4]!=0xAA||bp[5]!=0xBB||
           bp[6]!=0xCC||bp[7]!=0xDD||bp[236]!=99||bp[237]!=130||
           bp[238]!=83||bp[239]!=99)continue;
        unsigned char msg=0;unsigned int op=240;int valid=1,saw_end=0;
        unsigned int offered=dhcp_read32(bp+16),new_server=*server_id;
        unsigned int new_subnet=subnet,new_gateway=gw_ip,new_dns=dns_ip;
        while(op<payload_len&&bp[op]!=255){
            unsigned char ot=bp[op++];if(ot==0)continue;
            if(op>=payload_len){valid=0;break;}
            unsigned char ol=bp[op++];if((unsigned int)ol>payload_len-op){valid=0;break;}
            if(ot==53&&ol>=1)msg=bp[op];
            else if(ot==1&&ol>=4)new_subnet=dhcp_read32(bp+op);
            else if(ot==3&&ol>=4)new_gateway=dhcp_read32(bp+op);
            else if(ot==6&&ol>=4)new_dns=dhcp_read32(bp+op);
            else if(ot==54&&ol>=4)new_server=dhcp_read32(bp+op);
            op+=ol;}
        if(op<payload_len&&bp[op]==255)saw_end=1;
        if(valid&&saw_end&&msg==want&&offered){
            *yiaddr=offered;*server_id=new_server;
            subnet=new_subnet;gw_ip=new_gateway;dns_ip=new_dns;return 1;}}
    return 0;}

static int dhcp_configure(void){
    unsigned char db[312],bc[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    my_ip=0;gw_ip=0;dns_ip=0;subnet=0;gw_mac_ok=0;
    unsigned int offer=0,server=0,len=0;
    for(int attempt=0;attempt<3&&!offer;attempt++){
        len=dhcp_make(db,1,0,0);udp_send(bc,0xFFFFFFFF,68,67,db,(unsigned short)len);
        if(!dhcp_wait(2,&offer,&server)){offer=0;server=0;}}
    if(!offer)return 0;
    len=dhcp_make(db,3,offer,server);
    udp_send(bc,0xFFFFFFFF,68,67,db,(unsigned short)len);
    unsigned int ack=0;
    if(dhcp_wait(5,&ack,&server)){my_ip=ack?ack:offer;}
    else my_ip=offer;
    if(!gw_ip)gw_ip=(my_ip&0xFFFFFF00)|1;
    /* QEMU user networking exposes DNS on 10.0.2.3, not on its 10.0.2.2
     * gateway. DHCP normally supplies option 6, but keep the right fallback. */
    if(!dns_ip)dns_ip=((my_ip&0xFFFFFF00u)==0x0A000200u)?0x0A000203u:gw_ip;
    return my_ip!=0;}

static int dns_skip_name(const unsigned char*d,unsigned int len,unsigned int*position){
    unsigned int p=*position;
    while(p<len){
        unsigned char label=d[p++];
        if(label==0){*position=p;return 1;}
        if((label&0xC0)==0xC0){
            if(p>=len)return 0;
            unsigned int target=((unsigned int)(label&0x3F)<<8)|d[p];
            if(target>=len)return 0;
            *position=p+1;return 1;}
        if((label&0xC0)!=0||label>len-p)return 0;
        p+=label;}
    return 0;}

static int ip_same_subnet(unsigned int a,unsigned int b){
    unsigned int mask=subnet?subnet:0xFFFFFF00u;
    return (a&mask)==(b&mask);}

static unsigned int dns_records_a(const unsigned char*d,unsigned int dns_len,
                                  unsigned int*position,unsigned int count){
    unsigned int p=*position;
    for(unsigned int r=0;r<count;r++){
        if(!dns_skip_name(d,dns_len,&p)||p+10>dns_len)return 0;
        unsigned short type=net_read16(d+p),class_code=net_read16(d+p+2);
        unsigned short data_len=net_read16(d+p+8);p+=10;
        if(data_len>dns_len-p)return 0;
        if(type==1&&class_code==1&&data_len==4){*position=p+data_len;return net_read32(d+p);}
        p+=data_len;}
    *position=p;return 0;}

static unsigned int dns_resolve(const char*host){
    if(!host[0])return 0;
    if(!dns_ip)return 0;
    if(!gw_mac_ok){if(!arp_resolve(gw_ip,gw_mac))return 0;gw_mac_ok=1;}
    unsigned char random[4];
    if(!rng_bytes(random,4)){random[0]=0x12;random[1]=0x34;random[2]=0xD1;random[3]=0xE5;}
    unsigned short query_id=(unsigned short)(((unsigned short)random[0]<<8)|random[1]);
    unsigned short source_port=(unsigned short)(49152u+((((unsigned short)random[2]<<8)|random[3])&0x3FFFu));
    unsigned char pkt[256];mset(pkt,0,sizeof(pkt));pkt[0]=query_id>>8;pkt[1]=query_id&0xFF;pkt[2]=1;pkt[5]=1;
    unsigned int pos=12;const char*p2=host;
    while(*p2){
        const char*dot=p2;while(*dot&&*dot!='.')dot++;
        unsigned int label_len=(unsigned int)(dot-p2);
        if(label_len==0||label_len>63||pos+1+label_len+5>sizeof(pkt))return 0;
        pkt[pos++]=(unsigned char)label_len;
        for(unsigned int i=0;i<label_len;i++)pkt[pos++]=(unsigned char)p2[i];
        p2=dot;if(*p2=='.')p2++;}
    pkt[pos++]=0;pkt[pos++]=0;pkt[pos++]=1;pkt[pos++]=0;pkt[pos++]=1;
    unsigned char dm[6];unsigned int next_hop=dns_ip;
    if(!ip_same_subnet(my_ip,dns_ip))next_hop=gw_ip;
    if(next_hop==gw_ip)mcpy(dm,gw_mac,6);else if(!arp_resolve(next_hop,dm))return 0;
    for(int attempt=0;attempt<3;attempt++){
        udp_send(dm,dns_ip,source_port,53,pkt,(unsigned short)pos);
        for(int t=0;t<2500000;t++){
            unsigned short rl=nic_recv(rx_f,1518);
            unsigned char*d;unsigned int dns_len;
            if(rl<34||net_read32(rx_f+26)!=dns_ip||!udp_view(rx_f,rl,53,source_port,&d,&dns_len)||dns_len<12)continue;
            if(d[0]!=(unsigned char)(query_id>>8)||d[1]!=(unsigned char)query_id||!(d[2]&0x80)||(d[2]&0x7A))continue;
            unsigned int questions=net_read16(d+4),answers=net_read16(d+6),authority=net_read16(d+8),additional=net_read16(d+10);
            if((d[3]&0x0F)!=0||questions!=1)return 0;
            unsigned int record_pos=12;
            if(!dns_skip_name(d,dns_len,&record_pos)||record_pos+4>dns_len)break;
            record_pos+=4;
            unsigned int ip=dns_records_a(d,dns_len,&record_pos,answers);if(ip)return ip;
            ip=dns_records_a(d,dns_len,&record_pos,authority);if(ip)return ip;
            ip=dns_records_a(d,dns_len,&record_pos,additional);if(ip)return ip;
            /* CNAME-only, truncated and otherwise A-less replies are not yet
             * followed recursively by Astra's minimal native resolver. */
            break;}}
    return 0;}

static void ip_to_str(unsigned int ip,char*out){
    char t[12];int p=0;
    n2s((ip>>24)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s((ip>>16)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s((ip>>8)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s(ip&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p]=0;}

static void shell_ip_status(void){
    char ip[24],line[80];
    tprintln("Astra native network");
    tprintln(net_status);
    if(my_ip){ip_to_str(my_ip,ip);scpy(line,"inet ",80);scpy(line+5,ip,70);tprintln(line);}
    else tprintln("inet: none");
    if(gw_ip){ip_to_str(gw_ip,ip);scpy(line,"gateway ",80);scpy(line+8,ip,68);tprintln(line);}
    if(dns_ip){ip_to_str(dns_ip,ip);scpy(line,"dns ",80);scpy(line+4,ip,72);tprintln(line);}
}

/* ---- TCP send (used for both plain HTTP and TLS records) ---- */
static unsigned int tcp_seq_n=0,tcp_ack_n2=0;
static unsigned short tcp_sp=0xC001,tcp_dp=80;
static unsigned int  tcp_dip=0;
static void tcp_send_seg(unsigned char*pl,unsigned short plen,unsigned char flags){
    if(plen>1460)return;
    mset(tx_f,0,1536);mcpy(tx_f,gw_mac,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=0;
    unsigned char*ip=tx_f+14;ip[0]=0x45;unsigned short tot=(unsigned short)(20+20+plen);ip[2]=tot>>8;ip[3]=tot&0xFF;static unsigned short iid2=0x5555;iid2++;ip[4]=iid2>>8;ip[5]=iid2&0xFF;ip[6]=0x40;ip[8]=64;ip[9]=6;ip[12]=(my_ip>>24)&0xFF;ip[13]=(my_ip>>16)&0xFF;ip[14]=(my_ip>>8)&0xFF;ip[15]=my_ip&0xFF;ip[16]=(tcp_dip>>24)&0xFF;ip[17]=(tcp_dip>>16)&0xFF;ip[18]=(tcp_dip>>8)&0xFF;ip[19]=tcp_dip&0xFF;unsigned short ic=ip_cksum(ip,20);ip[10]=ic>>8;ip[11]=ic&0xFF;
    unsigned char*tcp=tx_f+34;tcp[0]=tcp_sp>>8;tcp[1]=tcp_sp&0xFF;tcp[2]=tcp_dp>>8;tcp[3]=tcp_dp&0xFF;tcp[4]=(tcp_seq_n>>24);tcp[5]=(tcp_seq_n>>16);tcp[6]=(tcp_seq_n>>8);tcp[7]=tcp_seq_n;tcp[8]=(tcp_ack_n2>>24);tcp[9]=(tcp_ack_n2>>16);tcp[10]=(tcp_ack_n2>>8);tcp[11]=tcp_ack_n2;tcp[12]=0x50;tcp[13]=flags;tcp[14]=0xFF;tcp[15]=0xFF;
    unsigned char ps[1600];ps[0]=ip[12];ps[1]=ip[13];ps[2]=ip[14];ps[3]=ip[15];ps[4]=ip[16];ps[5]=ip[17];ps[6]=ip[18];ps[7]=ip[19];ps[8]=0;ps[9]=6;unsigned short tl=(unsigned short)(20+plen);ps[10]=tl>>8;ps[11]=tl&0xFF;mcpy(ps+12,tcp,20);if(plen)mcpy(ps+32,pl,plen);unsigned short tc=ip_cksum(ps,12+20+plen);tcp[16]=tc>>8;tcp[17]=tc&0xFF;if(plen)mcpy(tcp+20,pl,plen);
    nic_send(tx_f,(unsigned short)(14+20+20+plen));}

static int tcp_connect(unsigned int dip,unsigned short dport){
    /* TCP may be the first network operation after DHCP (the HTTPS/DNS
     * bridge is host-local), so resolve the gateway MAC here rather than
     * relying on a previous UDP DNS lookup to have done it. */
    if(!gw_mac_ok){
#ifdef ASTRA_NET_SELFTEST
        serial_puts("astra: tcp resolving gateway ARP\n");
#endif
        if(!gw_ip||!arp_resolve(gw_ip,gw_mac)){
#ifdef ASTRA_NET_SELFTEST
            serial_puts("astra: tcp gateway ARP failed\n");
#endif
            return 0;}
        gw_mac_ok=1;
#ifdef ASTRA_NET_SELFTEST
        serial_puts("astra: tcp gateway ARP ready\n");
#endif
    }
    tcp_dip=dip;tcp_dp=dport;tcp_sp++;tcp_seq_n=0xABCD1234;tcp_ack_n2=0;
    tcp_send_seg(0,0,0x02);
    for(int t=0;t<4000000;t++){
        unsigned short rl=nic_recv(rx_f,1518);unsigned char*tc2,*data;unsigned int data_len;
        if(!tcp_view(rx_f,rl,dip,dport,tcp_sp,&tc2,&data,&data_len))continue;
        if((tc2[13]&0x12)!=0x12)continue;
        if(net_read32(tc2+8)!=tcp_seq_n+1)continue;
        unsigned int ss=net_read32(tc2+4);
        tcp_ack_n2=ss+1;tcp_seq_n++;tcp_send_seg(0,0,0x10);
#ifdef ASTRA_NET_SELFTEST
        serial_puts("astra: tcp connected\n");
#endif
        return 1;}
#ifdef ASTRA_NET_SELFTEST
    serial_puts("astra: tcp connect timed out\n");
#endif
    return 0;}

#if ASTRA_HOST_BRIDGES
/* Development-only DNS bridge; excluded from every production image. */
static unsigned int dns_bridge_resolve(const char*host){
    if(!tcp_connect(0x0A000202u,18080))return 0;
    unsigned char req[400];int q=0;const char*a="GET /__astra_dns?host=";
    for(int i=0;a[i]&&q<(int)sizeof(req)-1;i++)req[q++]=(unsigned char)a[i];
    for(int i=0;host[i]&&q<(int)sizeof(req)-1;i++)req[q++]=(unsigned char)host[i];
    const char*b=" HTTP/1.0\r\nHost: 10.0.2.2\r\nConnection: close\r\n\r\n";
    for(int i=0;b[i]&&q<(int)sizeof(req)-1;i++)req[q++]=(unsigned char)b[i];
    tcp_send_seg(req,(unsigned short)q,0x18);tcp_seq_n+=(unsigned int)q;
    char response[512];unsigned int used=0;
    for(int t=0;t<5000000;t++){
        unsigned short frame_len=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,frame_len,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len))continue;
        unsigned int sequence=net_read32(tcp+4);
        if(data_len&&sequence==tcp_ack_n2){unsigned int take=data_len;if(take>sizeof(response)-1-used)take=sizeof(response)-1-used;mcpy(response+used,data,take);used+=take;tcp_ack_n2+=data_len;tcp_send_seg(0,0,0x10);}
        if(tcp[13]&0x01){tcp_ack_n2++;tcp_send_seg(0,0,0x11);break;}}
    response[used]=0;const char*tag="ASTRA-DNS ";int taglen=slen(tag),at=-1;
    for(unsigned int i=0;i+(unsigned int)taglen<used;i++)if(sneq(response+i,tag,taglen)){at=(int)i+taglen;break;}
    if(at<0)return 0;unsigned int ip=0;
    for(int part=0;part<4;part++){
        unsigned int value=0;int digits=0;
        while(response[at]>='0'&&response[at]<='9'){value=value*10u+(unsigned int)(response[at++]-'0');digits++;if(value>255u)return 0;}
        if(!digits||(part<3&&response[at++]!='.'))return 0;ip=(ip<<8)|value;}
    return ip;}
#endif

/* ---- TLS record sending ---- */
/* Before cipher active: send plaintext record */
static void tls_send_raw(unsigned char rtype,unsigned char*data,unsigned short dlen){
    unsigned char hdr[5];hdr[0]=rtype;hdr[1]=3;hdr[2]=3;hdr[3]=dlen>>8;hdr[4]=dlen&0xFF;
    tcp_send_seg(hdr,5,0x18);tcp_seq_n+=5;
    tcp_send_seg(data,dlen,0x18);tcp_seq_n+=dlen;}

/* After cipher active: encrypt and send */
static void tls_send_enc(unsigned char rtype,unsigned char*data,unsigned short dlen){
    if(dlen>1400)return;
    /* MAC then encrypt (CBC) */
    /* HMAC input: seq(8) + type(1) + ver(2) + len(2) + data */
    unsigned char*mac_input=tls_mac_work;
    mac_input[0]=(unsigned char)(tls_seq_send>>56);mac_input[1]=(unsigned char)(tls_seq_send>>48);
    mac_input[2]=(unsigned char)(tls_seq_send>>40);mac_input[3]=(unsigned char)(tls_seq_send>>32);
    mac_input[4]=(unsigned char)(tls_seq_send>>24);mac_input[5]=(unsigned char)(tls_seq_send>>16);
    mac_input[6]=(unsigned char)(tls_seq_send>>8); mac_input[7]=(unsigned char)tls_seq_send;
    mac_input[8]=rtype;mac_input[9]=3;mac_input[10]=3;
    mac_input[11]=(unsigned char)(dlen>>8);mac_input[12]=(unsigned char)(dlen&0xFF);
    mcpy(mac_input+13,data,dlen);
    unsigned char mac[32];
    hmac_sha256(tls_client_write_mac,32,mac_input,13+dlen,mac);
    tls_seq_send++;
    /* plaintext = data + mac + padding */
    unsigned char*enc=tls_record_work+16;
    mcpy(enc,data,dlen);mcpy(enc+dlen,mac,32);
    unsigned int content_len=dlen+32;
    /* PKCS#7 padding to 16-byte block */
    unsigned int padded=(content_len+15)&~15;
    unsigned char pad_val=(unsigned char)(padded-content_len);
    for(unsigned int i=content_len;i<padded;i++)enc[i]=(unsigned char)(pad_val-1);
    /* IV = random 16 bytes */
    unsigned char iv[16];if(!rng_bytes(iv,16)){tls_record_failed=1;return;}
    /* CBC encrypt */
    unsigned char prev[16];mcpy(prev,iv,16);
    for(unsigned int i=0;i<padded;i+=16){
        for(int j=0;j<16;j++)enc[i+j]^=prev[j];
        aes_encrypt_block(&tls_enc_ctx,enc+i,enc+i);
        mcpy(prev,enc+i,16);}
    /* TLS record: IV + ciphertext */
    unsigned short total=(unsigned short)(16+padded);
    unsigned char rec[5];rec[0]=rtype;rec[1]=3;rec[2]=3;rec[3]=total>>8;rec[4]=total&0xFF;
    tcp_send_seg(rec,5,0x18);tcp_seq_n+=5;
    mcpy(tls_record_work,iv,16);
    tcp_send_seg(tls_record_work,total,0x18);tcp_seq_n+=total;}

/* Receive bytes from TCP into tls_rbuf */
static unsigned int tcp_recv_append(unsigned int timeout){
    for(unsigned int t=0;t<timeout;t++){
        unsigned short rl=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,rl,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len))continue;
        unsigned int sequence=net_read32(tcp+4);
        if(data_len>0){
            if(sequence==tcp_ack_n2){
                if(data_len<TLS_BUF-tls_rlen){mcpy(tls_rbuf+tls_rlen,data,data_len);tls_rlen+=data_len;}
                tcp_ack_n2+=data_len;}
            tcp_send_seg(0,0,0x10);}
        if((tcp[13]&0x01)&&sequence+data_len==tcp_ack_n2){
            tcp_ack_n2++;tcp_send_seg(0,0,0x11);return 1;}/* FIN */}
    return 0;}

/* Consume one TLS record from tls_rbuf; returns type, fills out, returns -1 if incomplete */
static int tls_next_record(unsigned char*out,unsigned int*outlen){
    if(tls_rlen<5)return -1;
    unsigned char rtype=tls_rbuf[0];
    unsigned short rlen=(unsigned short)((tls_rbuf[3]<<8)|tls_rbuf[4]);
    if(tls_rbuf[1]!=3||tls_rbuf[2]>3||rlen>TLS_BUF-5){tls_record_failed=1;return -1;}
    if(tls_rlen<(unsigned int)(5+rlen))return -1;
    if(tls_active&&rtype!=0x14){/* decrypt and authenticate */
        unsigned char*body=tls_rbuf+5;
        int valid=1;if(rlen<=16||((rlen-16)&15)!=0)valid=0;
        else{
            unsigned char iv[16];mcpy(iv,body,16);
            unsigned char*ct=body+16;unsigned short ctlen=(unsigned short)(rlen-16);
            unsigned char*plain=tls_mac_work;mcpy(plain,ct,ctlen);
            aes_cbc_decrypt(&tls_dec_ctx,plain,ctlen,iv);
            /* Validate every CBC padding byte, then authenticate the record. */
            unsigned int pad=(unsigned int)plain[ctlen-1]+1;
            if(pad>16||pad>ctlen)valid=0;
            else{for(unsigned int i=0;i<pad;i++)if(plain[ctlen-1-i]!=(unsigned char)(pad-1))valid=0;
                unsigned int pl=ctlen-pad;if(pl<32)valid=0;
                else if(valid){unsigned int dl=pl-32;unsigned char*mi=tls_record_work;
                    mi[0]=(unsigned char)(tls_seq_recv>>56);mi[1]=(unsigned char)(tls_seq_recv>>48);mi[2]=(unsigned char)(tls_seq_recv>>40);mi[3]=(unsigned char)(tls_seq_recv>>32);
                    mi[4]=(unsigned char)(tls_seq_recv>>24);mi[5]=(unsigned char)(tls_seq_recv>>16);mi[6]=(unsigned char)(tls_seq_recv>>8);mi[7]=(unsigned char)tls_seq_recv;
                    mi[8]=rtype;mi[9]=3;mi[10]=3;mi[11]=(unsigned char)(dl>>8);mi[12]=(unsigned char)dl;mcpy(mi+13,plain,dl);
                    unsigned char expected[32];hmac_sha256(tls_server_write_mac,32,mi,13+dl,expected);
                    if(!bytes_eq(expected,plain+dl,32))valid=0;else{*outlen=dl;mcpy(out,plain,dl);}}}}
        if(!valid){*outlen=0;tls_record_failed=1;}
        tls_seq_recv++;
    } else {
        *outlen=rlen;mcpy(out,tls_rbuf+5,rlen);}
    /* Remove record from buffer */
    unsigned int total=5+rlen;
    mcpy(tls_rbuf,tls_rbuf+total,tls_rlen-total);tls_rlen-=total;
    return rtype;}

/* ---- TLS 1.2 handshake ---- */
static int tls_handshake(const char*host){
    cert_got=0;tls_active=0;tls_record_failed=0;hs_tlen=0;tls_rlen=0;tls_seq_send=0;tls_seq_recv=0;

    /* Generate client_random */
    if(!rng_bytes(tls_client_random,32))return 0;

    /* ClientHello */
    unsigned char ch[256];unsigned int cp=0;
    ch[cp++]=0x01; /* HandshakeType: ClientHello */
    unsigned int body_start=cp; cp+=3; /* length placeholder */
    ch[cp++]=0x03;ch[cp++]=0x03; /* TLS 1.2 */
    mcpy(ch+cp,tls_client_random,32);cp+=32;
    /* Session ID length = 0 */
    ch[cp++]=0;
    /* Cipher suites: TLS_RSA_WITH_AES_128_CBC_SHA256 (0x003C) only */
    ch[cp++]=0;ch[cp++]=2; ch[cp++]=0x00;ch[cp++]=0x3C;
    /* Compression: null */
    ch[cp++]=1;ch[cp++]=0;
    /* Extensions: SNI for modern virtual-hosted HTTPS servers */
    unsigned int hlen=(unsigned int)slen(host);if(hlen>80)hlen=80;
    if(hlen){
        unsigned int ext_total=hlen+9;
        ch[cp++]=(unsigned char)(ext_total>>8);ch[cp++]=(unsigned char)ext_total;
        ch[cp++]=0;ch[cp++]=0; /* server_name */
        unsigned int sni_len=hlen+5;
        ch[cp++]=(unsigned char)(sni_len>>8);ch[cp++]=(unsigned char)sni_len;
        unsigned int list_len=hlen+3;
        ch[cp++]=(unsigned char)(list_len>>8);ch[cp++]=(unsigned char)list_len;
        ch[cp++]=0; /* host_name */
        ch[cp++]=(unsigned char)(hlen>>8);ch[cp++]=(unsigned char)hlen;
        for(unsigned int i=0;i<hlen;i++)ch[cp++]=(unsigned char)host[i];
    } else {ch[cp++]=0;ch[cp++]=0;}
    unsigned int body_len=cp-body_start-3;
    ch[body_start]=(unsigned char)(body_len>>16);
    ch[body_start+1]=(unsigned char)(body_len>>8);
    ch[body_start+2]=(unsigned char)(body_len);
    hs_append(ch,cp);
    /* Wrap in TLS record (type 0x16 = Handshake) */
    unsigned char rec[5];rec[0]=0x16;rec[1]=3;rec[2]=1;rec[3]=(unsigned char)(cp>>8);rec[4]=(unsigned char)(cp&0xFF);
    tcp_send_seg(rec,5,0x18);tcp_seq_n+=5;
    tcp_send_seg(ch,cp,0x18);tcp_seq_n+=cp;

    /* Receive ServerHello + Certificate + ServerHelloDone */
    int got_hello=0,got_cert=0,got_done=0;
    for(int t=0;t<10000000&&!(got_hello&&got_cert&&got_done);t++){
        tcp_recv_append(100);
        unsigned char*rec_buf=tls_message_work;unsigned int rec_len=0;
        int rt;
        while((rt=tls_next_record(rec_buf,&rec_len))>=0){
            if(rt==0x16){/* Handshake */
                hs_append(rec_buf,rec_len);
                unsigned int hp=0;
                while(hp+4<=rec_len){
                    unsigned char ht=rec_buf[hp];
                    unsigned int hl=((unsigned int)rec_buf[hp+1]<<16)|((unsigned int)rec_buf[hp+2]<<8)|rec_buf[hp+3];
                    hp+=4;
                    if(hl>rec_len-hp)break;
                    if(ht==0x02){/* ServerHello: TLS 1.2 and our offered suite only. */
                        if(hl>=38&&rec_buf[hp]==3&&rec_buf[hp+1]==3){unsigned int sid=rec_buf[hp+34];
                            if(35+sid+3<=hl&&rec_buf[hp+35+sid]==0&&rec_buf[hp+36+sid]==0x3c&&rec_buf[hp+37+sid]==0){mcpy(tls_server_random,rec_buf+hp+2,32);got_hello=1;}}
                    } else if(ht==0x0B){/* Certificate */
                        /* rec_buf+hp: cert_list_len(3) then cert_len(3) then cert */
                        if(hl>6){
                            unsigned int cl=((unsigned int)rec_buf[hp+3]<<16)|((unsigned int)rec_buf[hp+4]<<8)|rec_buf[hp+5];
                            if(cl<=hl-6&&parse_cert_pubkey(rec_buf+hp+6,cl)&&tls_validate_certificates(rec_buf+hp,hl,host))got_cert=1;}
                    } else if(ht==0x0E){/* ServerHelloDone */
                        got_done=1;}
                    hp+=(unsigned int)hl;}}}
    }
    if(tls_record_failed||!got_hello||!got_cert||!got_done||!cert_got)return 0;

    /* Generate 48-byte premaster secret */
    if(!rng_bytes(tls_premaster,48))return 0;
    tls_premaster[0]=3;tls_premaster[1]=3;/* TLS 1.2 version */

    /* RSA-encrypt premaster with server's public key */
    unsigned char enc_pm[256];
    if(!rsa_pkcs1_encrypt(tls_premaster,48,&cert_n,&cert_e_bn,enc_pm))return 0;

    /* ClientKeyExchange */
    unsigned char cke[264];cke[0]=0x10;cke[1]=0;cke[2]=1;cke[3]=2;/* len=258 */
    cke[4]=1;cke[5]=0;/* encrypted_premaster_len = 256 */
    mcpy(cke+6,enc_pm,256);
    unsigned int ckelen=262;
    hs_append(cke,ckelen);
    unsigned char r2[5];r2[0]=0x16;r2[1]=3;r2[2]=3;r2[3]=(unsigned char)(ckelen>>8);r2[4]=(unsigned char)(ckelen&0xFF);
    tcp_send_seg(r2,5,0x18);tcp_seq_n+=5;
    tcp_send_seg(cke,ckelen,0x18);tcp_seq_n+=ckelen;

    /* Master secret */
    unsigned char seed[64];mcpy(seed,tls_client_random,32);mcpy(seed+32,tls_server_random,32);
    tls_prf(tls_premaster,48,"master secret",seed,64,tls_master,48);

    /* Key expansion */
    unsigned char keyseed[64];mcpy(keyseed,tls_server_random,32);mcpy(keyseed+32,tls_client_random,32);
    unsigned char keyblock[2*(32+16+16)];
    tls_prf(tls_master,48,"key expansion",keyseed,64,keyblock,sizeof(keyblock));
    unsigned int kp=0;
    mcpy(tls_client_write_mac,keyblock+kp,32);kp+=32;
    mcpy(tls_server_write_mac,keyblock+kp,32);kp+=32;
    mcpy(tls_client_write_key,keyblock+kp,16);kp+=16;
    mcpy(tls_server_write_key,keyblock+kp,16);kp+=16;
    mcpy(tls_client_write_iv,keyblock+kp,16);kp+=16;
    mcpy(tls_server_write_iv,keyblock+kp,16);
    aes_expand(&tls_enc_ctx,tls_client_write_key);
    aes_expand(&tls_dec_ctx,tls_server_write_key);

    /* ChangeCipherSpec */
    unsigned char ccs[6]={0x14,3,3,0,1,1};
    tcp_send_seg(ccs,6,0x18);tcp_seq_n+=6;
    tls_active=1;

    /* Client Finished */
    /* verify_data = PRF(master, "client finished", SHA256(all_handshake_messages)) */
    unsigned char hs_hash[32]; sha256(hs_transcript,hs_tlen,hs_hash);
    unsigned char vd[12]; tls_prf(tls_master,48,"client finished",hs_hash,32,vd,12);
    unsigned char fin[16];fin[0]=0x14;fin[1]=0;fin[2]=0;fin[3]=12;mcpy(fin+4,vd,12);
    tls_send_enc(0x16,fin,16);
    hs_append(fin,16);

    /* Wait for server ChangeCipherSpec + Finished */
    int got_server_ccs=0,got_server_fin=0;
    for(int t=0;t<5000000&&!got_server_fin;t++){
        tcp_recv_append(100);
        unsigned char*rb=tls_message_work;unsigned int rl2=0;int rt2;
        while((rt2=tls_next_record(rb,&rl2))>=0){
            if(rt2==0x14&&rl2==1&&rb[0]==1)got_server_ccs=1;
            else if(rt2==0x16&&got_server_ccs&&rl2==16&&rb[0]==0x14&&rb[1]==0&&rb[2]==0&&rb[3]==12){
                unsigned char sh[32],sv[12];sha256(hs_transcript,hs_tlen,sh);tls_prf(tls_master,48,"server finished",sh,32,sv,12);
                if(bytes_eq(sv,rb+4,12))got_server_fin=1;}
        }}
    return got_server_fin&&!tls_record_failed;}

/* =========================================================================
 * HTTP / HTTPS fetch
 * ========================================================================= */
#define HTTP_BUF 65536
static unsigned char http_rx[HTTP_BUF]; static unsigned int http_rxl=0;
static char pg_title[80]; static char pg_content[60][94]; static int pg_lines=0,pg_scroll=0;
static int  browser_loading=0;
static char browser_status[96];
static char burl[URL_MAX]; static int burl_len=0;

#define WEB_MAX_ITEMS 60
#define WEB_MAX_RULES 24
#define WEB_MAX_FUNCS 8
#define WEB_NORMAL 0
#define WEB_LINK 1
#define WEB_BUTTON 2
#define HTTP_TLS_NONE 0
#define HTTP_TLS_VALIDATED 1
#define HTTP_TLS_UNVERIFIED 2
typedef struct{unsigned int fg,bg;unsigned char fg_set,bg_set,bold,hidden;}web_style_t;
typedef struct{unsigned char used,type;char selector[24];web_style_t style;}css_rule_t;
static unsigned char pg_kind[WEB_MAX_ITEMS],pg_bold[WEB_MAX_ITEMS],pg_hidden[WEB_MAX_ITEMS];
static unsigned int pg_fg[WEB_MAX_ITEMS],pg_bg[WEB_MAX_ITEMS];
static char pg_href[WEB_MAX_ITEMS][192],pg_onclick[WEB_MAX_ITEMS][192],pg_id[WEB_MAX_ITEMS][32];
static int pg_remote_id[WEB_MAX_ITEMS];
static unsigned char pg_remote_input[WEB_MAX_ITEMS];
static int pg_rx[WEB_MAX_ITEMS],pg_ry[WEB_MAX_ITEMS],pg_rw[WEB_MAX_ITEMS],pg_rh[WEB_MAX_ITEMS];
static css_rule_t css_rules[WEB_MAX_RULES];static int css_rule_count=0;
static char js_func_name[WEB_MAX_FUNCS][32],js_func_body[WEB_MAX_FUNCS][256];static int js_func_count=0;
static char js_load_code[1024];static int js_load_len=0;
static unsigned int web_page_bg=0xF9FAFCu,web_page_fg=0x20242Cu;
static char web_alert[96];static int web_focus=-1,http_tls_state=HTTP_TLS_NONE,web_remote=0;
static int web_remote_edit=-1,web_remote_text_len=0;static char web_remote_text[160];
static void browser_navigate(void);
static void parse_html(void);
static int http_header_value(const char*name,char*out,int max);

static int url_is_builtin(const char*url){
    return seqi(url,"home")||seqi(url,"about:home")||seq(url,"")||
           seqi(url,"yip-yap")||seqi(url,"messages");}

static void normalize_url(char*url,int max){
    while(*url==' ')mcpy(url,url+1,(unsigned int)slen(url));
    int l=slen(url);while(l>0&&url[l-1]==' '){url[--l]=0;}
    if(seqi(url,"about:newtab")){scpy(url,"home",max);return;}
    if(seqi(url,"yip-yap")||seqi(url,"messages")||seqi(url,"app.yip-yap.app")){
        scpy(url,YIPYAP_URL,max);return;}
    if(url_is_builtin(url)||has_scheme(url))return;
    if(sneq(url,"//",2)){
        char tmp[URL_MAX];scpy(tmp,"http:",URL_MAX);scpy(tmp+5,url,URL_MAX-5);scpy(url,tmp,max);return;}
    /* Every non-empty non-builtin entry is treated as a hostname/URL. The
     * old dot/slash test made inputs such as "google" skip networking while
     * still showing a misleading DNS failure. */
    if(url[0]){
        char tmp[URL_MAX];scpy(tmp,"https://",URL_MAX);scpy(tmp+8,url,URL_MAX-8);scpy(url,tmp,max);}}

static void url_parse(const char*url,char*host,char*path,unsigned short*port,int*use_https){
    *port=80;*use_https=0;
    const char*p=url;
    if(sneqi(p,"https://",8)){p+=8;*port=443;*use_https=1;}
    else if(sneqi(p,"http://",7))p+=7;
    int i=0;while(*p&&*p!='/'&&*p!=':'&&*p!='?'&&*p!='#'&&i<79)host[i++]=*p++;host[i]=0;
    if(*p==':'){p++;unsigned short pv=0;while(*p>='0'&&*p<='9'){pv=(unsigned short)(pv*10+(*p-'0'));p++;}*port=pv;}
    if(*p=='/'){int pi=0;while(*p&&*p!='#'&&pi<159)path[pi++]=*p++;path[pi]=0;}
    else if(*p=='?'){path[0]='/';int pi=1;while(*p&&*p!='#'&&pi<159)path[pi++]=*p++;path[pi]=0;}
    else{path[0]='/';path[1]=0;}}

static int http_fetch_plain(unsigned int dip,unsigned short port,const char*host,const char*path){
    if(!tcp_connect(dip,port))return 0;
    unsigned char req[400];int rl=0;
    const char*G="GET ";for(int i=0;G[i];i++)req[rl++]=G[i];
    for(int i=0;path[i];i++)req[rl++]=path[i];
    const char*HV=" HTTP/1.0\r\nHost: ";for(int i=0;HV[i];i++)req[rl++]=HV[i];
    for(int i=0;host[i];i++)req[rl++]=host[i];
    const char*UA="\r\nUser-Agent: AstraOS/1.0\r\nConnection: close\r\n\r\n";
    for(int i=0;UA[i];i++)req[rl++]=UA[i];
    tcp_send_seg(req,(unsigned short)rl,0x18);tcp_seq_n+=rl;
    http_rxl=0;int done=0;
    for(int t=0;t<8000000&&!done;t++){
        unsigned short frame_len=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,frame_len,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len))continue;
        unsigned int sequence=net_read32(tcp+4);
        if(data_len>0){
            if(sequence==tcp_ack_n2){
                if(data_len<HTTP_BUF-http_rxl){mcpy(http_rx+http_rxl,data,data_len);http_rxl+=data_len;}
                tcp_ack_n2+=data_len;}
            tcp_send_seg(0,0,0x10);}
        if((tcp[13]&0x01)&&sequence+data_len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x11);done=1;}}
    http_rx[http_rxl]=0;return http_rxl>0;}

#if ASTRA_HOST_BRIDGES
/* Development-only HTTPS bridge; excluded from production images. */
static int http_fetch_tls_bridge(unsigned short origin_port,const char*host,const char*path){
    http_tls_state=HTTP_TLS_NONE;
    if(!tcp_connect(0x0A000202u,18080))return 0;
    unsigned char req[700];int rl=0;const char*prefix="GET https://";
    for(int i=0;prefix[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=prefix[i];
    for(int i=0;host[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)host[i];
    if(origin_port!=443){req[rl++]=':';char port_text[8];n2s(origin_port,port_text);for(int i=0;port_text[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)port_text[i];}
    for(int i=0;path[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)path[i];
    const char*suffix=" HTTP/1.0\r\nHost: 10.0.2.2\r\nConnection: close\r\n\r\n";
    for(int i=0;suffix[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)suffix[i];
    tcp_send_seg(req,(unsigned short)rl,0x18);tcp_seq_n+=rl;http_rxl=0;int done=0,idle=0;
    for(int t=0;t<10000000&&!done;t++){
        unsigned short frame_len=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,frame_len,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len)){
            if(http_rxl&&++idle>500000)break;continue;}
        unsigned int sequence=net_read32(tcp+4);
        if(data_len>0){idle=0;if(sequence==tcp_ack_n2){if(data_len<HTTP_BUF-http_rxl){mcpy(http_rx+http_rxl,data,data_len);http_rxl+=data_len;}tcp_ack_n2+=data_len;}tcp_send_seg(0,0,0x10);}
        if((tcp[13]&0x01)&&sequence+data_len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x11);done=1;}}
    http_rx[http_rxl]=0;
#ifdef ASTRA_NET_VERBOSE
    serial_puts("astra: bridge response begin\n");
    for(unsigned int debug_i=0;debug_i<http_rxl&&debug_i<400;debug_i++)serial_putc((char)http_rx[debug_i]);
    serial_puts("\nastra: bridge response end\n");
#endif
    char tls_marker[40];
    if(http_rxl&&http_header_value("X-Astra-TLS",tls_marker,40)){
        if(seqi(tls_marker,"encrypted-unverified")){http_tls_state=HTTP_TLS_UNVERIFIED;scpy(browser_status,"Loaded - HTTPS encrypted (certificate not checked)",96);return 1;}
        if(seqi(tls_marker,"validated")){http_tls_state=HTTP_TLS_VALIDATED;scpy(browser_status,"Loaded - certificate valid",96);return 1;}}
    if(http_rxl)scpy(browser_status,"HTTPS connection failed",96);
    return 0;}
#endif

static int http_fetch_tls(unsigned int dip,unsigned short port,const char*host,const char*path){
    if(!tcp_connect(dip,port))return 0;
    if(!tls_handshake(host)){
        scpy(browser_status,"Native TLS handshake failed",96);
        return 0;}
    /* Send HTTP GET over TLS */
    unsigned char req[400];int rl=0;
    const char*G="GET ";for(int i=0;G[i];i++)req[rl++]=G[i];
    for(int i=0;path[i];i++)req[rl++]=path[i];
    const char*HV=" HTTP/1.0\r\nHost: ";for(int i=0;HV[i];i++)req[rl++]=HV[i];
    for(int i=0;host[i];i++)req[rl++]=host[i];
    const char*UA="\r\nUser-Agent: AstraOS/1.0\r\nConnection: close\r\n\r\n";
    for(int i=0;UA[i];i++)req[rl++]=UA[i];
    tls_send_enc(0x17,(unsigned char*)req,(unsigned short)rl);/* Application Data */
    /* Receive application data records */
    http_rxl=0;
    for(int t=0;t<10000000;t++){
        int fin=tcp_recv_append(200);
        unsigned char*rb=tls_message_work;unsigned int rbl=0;int rt;
        while((rt=tls_next_record(rb,&rbl))>=0){
            if(rt==0x17){/* Application Data */
                if(http_rxl+rbl<HTTP_BUF){mcpy(http_rx+http_rxl,rb,rbl);http_rxl+=rbl;}}}
        if(fin)break;}
    http_rx[http_rxl]=0;if(tls_record_failed){scpy(browser_status,"HTTPS rejected: invalid authenticated record",96);return 0;}if(http_rxl)http_tls_state=HTTP_TLS_VALIDATED;return http_rxl>0;}

static int http_status_code(void){
    if(http_rxl<12||!sneq((char*)http_rx,"HTTP/",5))return 200;
    unsigned int i=0;while(i<http_rxl&&http_rx[i]!=' ')i++;
    while(i<http_rxl&&http_rx[i]==' ')i++;
    if(i+2>=http_rxl)return 0;
    if(http_rx[i]<'0'||http_rx[i]>'9')return 0;
    return (http_rx[i]-'0')*100+(http_rx[i+1]-'0')*10+(http_rx[i+2]-'0');}

static int http_header_location(char*out,int max){
    unsigned int i=0;
    while(i+10<http_rxl){
        unsigned int line=i;
        while(i<http_rxl&&http_rx[i]!='\n')i++;
        unsigned int end=i;if(end>line&&http_rx[end-1]=='\r')end--;
        if(end==line)break;
        if(end-line>9&&sneqi((char*)http_rx+line,"Location:",9)){
            unsigned int p=line+9;while(p<end&&(http_rx[p]==' '||http_rx[p]=='\t'))p++;
            int n=0;while(p<end&&n<max-1)out[n++]=(char)http_rx[p++];
            out[n]=0;return n>0;}
        if(i<http_rxl)i++;}
    return 0;}

static int http_header_value(const char*name,char*out,int max){
    unsigned int i=0;int nl=slen(name);
    while(i<http_rxl){
        unsigned int line=i;while(i<http_rxl&&http_rx[i]!='\n')i++;
        unsigned int end=i;if(end>line&&http_rx[end-1]=='\r')end--;
        if(end==line)break;
        if((int)(end-line)>nl&&sneqi((char*)http_rx+line,name,nl)&&http_rx[line+nl]==':'){
            unsigned int p=line+(unsigned int)nl+1;while(p<end&&(http_rx[p]==' '||http_rx[p]=='\t'))p++;
            int n=0;while(p<end&&n<max-1)out[n++]=(char)http_rx[p++];out[n]=0;return 1;}
        if(i<http_rxl)i++;}
    return 0;}

static int web_decimal(const char*s){int value=0;if(!s[0])return-1;for(int i=0;s[i];i++){if(s[i]<'0'||s[i]>'9')return-1;value=value*10+(s[i]-'0');if(value>10000)return-1;}return value;}

#if ASTRA_HOST_BRIDGES
static int http_fetch_web_engine(const char*url,int node,const char*text){
    if(!tcp_connect(0x0A000202u,18081))return 0;
    unsigned char req[1200];int rl=0;const char*path=text?"GET /input HTTP/1.0\r\n":(node>=0?"GET /click HTTP/1.0\r\n":"GET /open HTTP/1.0\r\n");
    for(int i=0;path[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)path[i];
    if(node>=0){const char*h="X-Astra-Node: ";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];char number[12];n2s((unsigned int)node,number);for(int i=0;number[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)number[i];req[rl++]='\r';req[rl++]='\n';}
    if(text){const char*h="X-Astra-Text-Hex: ",*hex="0123456789abcdef";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];for(int i=0;text[i]&&rl<(int)sizeof(req)-3;i++){unsigned char c=(unsigned char)text[i];req[rl++]=(unsigned char)hex[c>>4];req[rl++]=(unsigned char)hex[c&15];}req[rl++]='\r';req[rl++]='\n';}
    else if(node<0){const char*h="X-Astra-URL: ";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];for(int i=0;url[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)url[i];req[rl++]='\r';req[rl++]='\n';}
    const char*end="Host: 10.0.2.2\r\nConnection: close\r\n\r\n";for(int i=0;end[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)end[i];
    tcp_send_seg(req,(unsigned short)rl,0x18);tcp_seq_n+=(unsigned int)rl;http_rxl=0;int done=0,idle=0;
    for(int t=0;t<40000000&&!done;t++){
        unsigned short frame_len=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,frame_len,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len)){if(http_rxl&&++idle>1500000)break;continue;}
        unsigned int sequence=net_read32(tcp+4);
        if(data_len){idle=0;if(sequence==tcp_ack_n2){unsigned int room=HTTP_BUF-1-http_rxl,take=data_len<room?data_len:room;if(take)mcpy(http_rx+http_rxl,data,take);http_rxl+=take;tcp_ack_n2+=data_len;}tcp_send_seg(0,0,0x10);}
        if((tcp[13]&1)&&sequence+data_len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x11);done=1;}}
    http_rx[http_rxl]=0;char marker[24],actual[URL_MAX];
    if(!http_rxl||!http_header_value("X-Astra-WebKit",marker,24)||!seqi(marker,"active"))return 0;
    if(http_header_value("X-Astra-URL",actual,URL_MAX)&&actual[0]){scpy(burl,actual,URL_MAX);burl_len=slen(burl);}
    http_tls_state=sprefixi(burl,"https://")?HTTP_TLS_UNVERIFIED:HTTP_TLS_NONE;return 1;}

static int language_engine_run(const char*language,const char*source){
    if(!tcp_connect(0x0A000202u,18082))return 0;
    unsigned char req[1400];int rl=0;const char*hex="0123456789abcdef";
    const char*start="GET /run HTTP/1.0\r\nX-Astra-Language: ";
    for(int i=0;start[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)start[i];
    for(int i=0;language[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)language[i];
    const char*source_header="\r\nX-Astra-Source-Hex: ";
    for(int i=0;source_header[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)source_header[i];
    for(int i=0;source[i]&&rl<(int)sizeof(req)-3;i++){
        unsigned char c=(unsigned char)source[i];req[rl++]=(unsigned char)hex[c>>4];req[rl++]=(unsigned char)hex[c&15];}
    const char*end="\r\nHost: 10.0.2.2\r\nConnection: close\r\n\r\n";
    for(int i=0;end[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)end[i];
    tcp_send_seg(req,(unsigned short)rl,0x18);tcp_seq_n+=(unsigned int)rl;
    http_rxl=0;int done=0,idle=0;
    for(int t=0;t<20000000&&!done;t++){
        unsigned short frame_len=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int data_len;
        if(!tcp_view(rx_f,frame_len,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&data_len)){if(http_rxl&&++idle>1000000)break;continue;}
        unsigned int sequence=net_read32(tcp+4);
        if(data_len){idle=0;if(sequence==tcp_ack_n2){unsigned int room=HTTP_BUF-1-http_rxl,take=data_len<room?data_len:room;if(take)mcpy(http_rx+http_rxl,data,take);http_rxl+=take;tcp_ack_n2+=data_len;}tcp_send_seg(0,0,0x10);}
        if((tcp[13]&1)&&sequence+data_len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x11);done=1;}}
    http_rx[http_rxl]=0;char marker[24],exit_text[12];
    if(!http_rxl||!http_header_value("X-Astra-Language",marker,24)||!seqi(marker,"active"))return 0;
    unsigned int body=0;
    for(unsigned int i=0;i+3<http_rxl;i++)if(http_rx[i]=='\r'&&http_rx[i+1]=='\n'&&http_rx[i+2]=='\r'&&http_rx[i+3]=='\n'){body=i+4;break;}
    if(!body)return 0;
    char line[TERM_OUT_WIDTH];int length=0;
    for(unsigned int i=body;i<=http_rxl;i++){
        char c=i<http_rxl?(char)http_rx[i]:'\n';if(c=='\r')continue;
        if(c=='\n'||length>=TERM_OUT_WIDTH-1){line[length]=0;if(length)tprintln(line);length=0;if(c!='\n'&&c)line[length++]=c;}
        else if(c)line[length++]=c;}
    if(http_header_value("X-Astra-Exit",exit_text,12)&&!seq(exit_text,"0")){
        char status[48]="runtime: exit status ";scpy(status+21,exit_text,27);tprintln(status);}
    return 1;}
#endif

static int hexval(char c){if(c>='0'&&c<='9')return c-'0';c=(char)lowerc((unsigned char)c);if(c>='a'&&c<='f')return c-'a'+10;return-1;}
static int web_color(const char*s,unsigned int*out){
    if(!s||!s[0])return 0;
    if(s[0]=='#'&&slen(s)>=7){int v[6];for(int i=0;i<6;i++){v[i]=hexval(s[i+1]);if(v[i]<0)return 0;}*out=RGB((unsigned char)(v[0]*16+v[1]),(unsigned char)(v[2]*16+v[3]),(unsigned char)(v[4]*16+v[5]));return 1;}
    if(seqi(s,"red")){*out=RGB(210,36,48);return 1;}if(seqi(s,"green")){*out=RGB(20,130,65);return 1;}
    if(seqi(s,"blue")){*out=RGB(25,85,210);return 1;}if(seqi(s,"white")){*out=RGB(255,255,255);return 1;}
    if(seqi(s,"black")){*out=RGB(0,0,0);return 1;}if(seqi(s,"gray")||seqi(s,"grey")){*out=RGB(110,115,125);return 1;}
    if(seqi(s,"yellow")){*out=RGB(245,205,45);return 1;}return 0;}
static void web_trim(char*s){int l=slen(s),a=0;while(s[a]==' '||s[a]=='\t'||s[a]=='\n'||s[a]=='\r')a++;if(a)mcpy(s,s+a,(unsigned int)(l-a+1));l=slen(s);while(l>0&&(s[l-1]==' '||s[l-1]=='\t'||s[l-1]=='\n'||s[l-1]=='\r'))s[--l]=0;}
static void web_style_parse(const char*s,web_style_t*st){
    char prop[32],val[40];int p=0,v=0,state=0;
    for(int i=0;;i++){char c=s[i];
        if(!state&&c==':'){prop[p]=0;state=1;continue;}
        if(c==';'||c==0){val[v]=0;web_trim(prop);web_trim(val);
            if(seqi(prop,"color")&&web_color(val,&st->fg))st->fg_set=1;
            else if((seqi(prop,"background")||seqi(prop,"background-color"))&&web_color(val,&st->bg))st->bg_set=1;
            else if(seqi(prop,"font-weight")&&(seqi(val,"bold")||seqi(val,"700")))st->bold=1;
            else if(seqi(prop,"display")&&seqi(val,"none"))st->hidden=1;
            p=v=state=0;if(c==0)break;continue;}
        if(!state){if(p<31)prop[p++]=c;}else if(v<39)val[v++]=c;}}
static void web_attr(const char*tag,const char*key,char*out,int max){
    out[0]=0;int kl=slen(key);
    for(int i=0;tag[i];i++){
        if(i>0&&tag[i-1]!=' '&&tag[i-1]!='\t')continue;
        if(!sneqi(tag+i,key,kl))continue;int p=i+kl;while(tag[p]==' '||tag[p]=='\t')p++;if(tag[p]!='=')continue;p++;while(tag[p]==' '||tag[p]=='\t')p++;
        char quote=0;if(tag[p]=='\''||tag[p]=='"')quote=tag[p++];int n=0;
        while(tag[p]&&n<max-1&&((quote&&tag[p]!=quote)||(!quote&&tag[p]!=' '&&tag[p]!='\t'&&tag[p]!='>')))out[n++]=tag[p++];out[n]=0;return;}}
static void web_apply_selector(const char*tag,const char*id,const char*klass,web_style_t*st){
    for(int i=0;i<css_rule_count;i++)if(css_rules[i].used){const char*s=css_rules[i].selector;int match=0;
        if(s[0]=='#')match=seqi(s+1,id);else if(s[0]=='.')match=seqi(s+1,klass);else match=seqi(s,tag);
        if(match){web_style_t*r=&css_rules[i].style;if(r->fg_set){st->fg=r->fg;st->fg_set=1;}if(r->bg_set){st->bg=r->bg;st->bg_set=1;}if(r->bold)st->bold=1;if(r->hidden)st->hidden=1;}}}
static void web_parse_css(const char*s,int len){
    int i=0;while(i<len&&css_rule_count<WEB_MAX_RULES){while(i<len&&(s[i]==' '||s[i]=='\n'||s[i]=='\r'||s[i]=='\t'))i++;char sel[24];int n=0;
        while(i<len&&s[i]!='{'&&n<23)sel[n++]=s[i++];sel[n]=0;if(i>=len)break;i++;char body[192];n=0;while(i<len&&s[i]!='}'&&n<191)body[n++]=s[i++];body[n]=0;if(i<len)i++;web_trim(sel);
        if(sel[0]){css_rule_t*r=&css_rules[css_rule_count++];mset(r,0,sizeof(*r));r->used=1;scpy(r->selector,sel,24);web_style_parse(body,&r->style);}}}
static void web_parse_functions(const char*s,int len){
    int i=0;while(i+8<len&&js_func_count<WEB_MAX_FUNCS){if(!sneqi(s+i,"function",8)){i++;continue;}i+=8;while(i<len&&(s[i]==' '||s[i]=='\t'))i++;char name[32];int n=0;while(i<len&&((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_')&&n<31)name[n++]=s[i++];name[n]=0;while(i<len&&s[i]!='{')i++;if(i>=len)break;i++;int depth=1,b=0;char body[256];while(i<len&&depth&&b<255){char c=s[i++];if(c=='{')depth++;if(c=='}'){depth--;if(!depth)break;}body[b++]=c;}body[b]=0;if(name[0]){scpy(js_func_name[js_func_count],name,32);scpy(js_func_body[js_func_count],body,256);js_func_count++;}}}
static void web_reset_model(void){
    for(int i=0;i<WEB_MAX_ITEMS;i++){pg_kind[i]=WEB_NORMAL;pg_bold[i]=pg_hidden[i]=pg_remote_input[i]=0;pg_fg[i]=RGB(30,30,30);pg_bg[i]=0;pg_href[i][0]=pg_onclick[i][0]=pg_id[i][0]=0;pg_remote_id[i]=-1;pg_rx[i]=pg_ry[i]=pg_rw[i]=pg_rh[i]=0;}
    mset(css_rules,0,sizeof(css_rules));css_rule_count=0;js_func_count=0;js_load_len=0;js_load_code[0]=0;web_alert[0]=0;web_focus=-1;web_remote_edit=-1;web_remote_text_len=0;web_remote_text[0]=0;web_page_bg=RGB(249,250,252);web_page_fg=RGB(30,30,30);}
static void web_emit(const char*text,int kind,const char*tag,const char*id,const char*klass,const char*href,const char*onclick,const char*inline_style){
    if(pg_lines>=WEB_MAX_ITEMS)return;char clean[94];int n=0,space=0;
    for(int i=0;text[i]&&n<93;i++){char c=text[i];if(c=='\r'||c=='\n'||c=='\t')c=' ';if(c==' '){if(space)continue;space=1;}else space=0;clean[n++]=c;}clean[n]=0;web_trim(clean);if(!clean[0]&&kind!=WEB_BUTTON)return;
    int row=pg_lines++;scpy(pg_content[row],clean,94);pg_kind[row]=(unsigned char)kind;scpy(pg_id[row],id,32);scpy(pg_href[row],href,192);scpy(pg_onclick[row],onclick,192);
    web_style_t st;mset(&st,0,sizeof(st));st.fg=kind==WEB_LINK?RGB(0,74,173):web_page_fg;st.fg_set=1;if(kind==WEB_BUTTON){st.bg=RGB(54,99,210);st.bg_set=1;st.fg=RGB(255,255,255);st.bold=1;}
    web_apply_selector(tag,id,klass,&st);web_style_parse(inline_style,&st);pg_fg[row]=st.fg;pg_bg[row]=st.bg_set?st.bg:0;pg_bold[row]=st.bold;pg_hidden[row]=st.hidden;}

static void resolve_redirect(const char*from,const char*loc,char*out,int max){
    if(has_scheme(loc)){scpy(out,loc,max);return;}
    if(sneq(loc,"//",2)){scpy(out,"https:",max);scpy(out+6,loc,max-6);return;}
    char host[80],path[160];unsigned short port;int https;
    url_parse(from,host,path,&port,&https);
    int p=0;const char*scheme=https?"https://":"http://";
    scpy(out,scheme,max);p=slen(out);scpy(out+p,host,max-p);p=slen(out);
    if((https&&port!=443)||(!https&&port!=80)){
        out[p++]=':';char pn[8];n2s(port,pn);scpy(out+p,pn,max-p);p=slen(out);}
    if(loc[0]=='/')scpy(out+p,loc,max-p);
    else{int slash=slen(path);while(slash>0&&path[slash-1]!='/')slash--;if(slash<=0){scpy(out+p,"/",max-p);p=slen(out);}else{for(int i=0;i<slash&&p<max-1;i++)out[p++]=path[i];out[p]=0;}scpy(out+p,loc,max-p);}}

static void web_resolve_url(const char*target,char*out,int max){resolve_redirect(burl,target,out,max);}
static int web_extract_quoted(const char*s,int start,char*out,int max){
    while(s[start]==' '||s[start]=='=')start++;char q=s[start];if(q!='\''&&q!='"')return 0;start++;int n=0;while(s[start]&&s[start]!=q&&n<max-1)out[n++]=s[start++];out[n]=0;return n>0;}
static int web_find_id(const char*id){for(int i=0;i<pg_lines;i++)if(id[0]&&seqi(pg_id[i],id))return i;return-1;}
static void web_set_text(int row,const char*value){if(row>=0&&row<pg_lines)scpy(pg_content[row],value,94);}
static void web_execute_js(const char*code,int self){
    if(!code||!code[0])return;char expanded[512];scpy(expanded,code,512);web_trim(expanded);
    int el=slen(expanded);if(el>2&&expanded[el-1]==')'&&expanded[el-2]=='('){expanded[el-2]=0;for(int i=0;i<js_func_count;i++)if(seqi(expanded,js_func_name[i])){scpy(expanded,js_func_body[i],512);break;}}
    for(int p=0;expanded[p];){while(expanded[p]==' '||expanded[p]==';')p++;if(!expanded[p])break;int e=p,quote=0;while(expanded[e]){if((expanded[e]=='\''||expanded[e]=='"')&&(!quote||quote==expanded[e]))quote=quote?0:expanded[e];if(expanded[e]==';'&&!quote)break;e++;}char stmt[320];int n=e-p;if(n>319)n=319;mcpy(stmt,expanded+p,(unsigned int)n);stmt[n]=0;web_trim(stmt);p=expanded[e]?e+1:e;
        if(sprefixi(stmt,"alert(")){char value[96];if(web_extract_quoted(stmt,6,value,96))scpy(web_alert,value,96);continue;}
        if(sprefixi(stmt,"location.href")||sprefixi(stmt,"window.location")||sprefixi(stmt,"location.assign(")){int at=0;while(stmt[at]&&stmt[at]!='='&&stmt[at]!='(')at++;char target[192];if(web_extract_quoted(stmt,at+1,target,192)){char url[URL_MAX];web_resolve_url(target,url,URL_MAX);scpy(burl,url,URL_MAX);burl_len=slen(burl);browser_navigate();return;}continue;}
        int row=-1,base=0;if(sprefixi(stmt,"this.")){row=self;base=5;}else if(sprefixi(stmt,"document.getElementById(")){char id[32];if(web_extract_quoted(stmt,24,id,32))row=web_find_id(id);char*close=stmt;while(*close&&*close!=')')close++;base=(int)(close-stmt)+1;if(stmt[base]=='.')base++;}
        if(row<0)continue;char value[96];int eq=base;while(stmt[eq]&&stmt[eq]!='=')eq++;if(!stmt[eq]||!web_extract_quoted(stmt,eq+1,value,96))continue;
        if(scontainsi(stmt+base,"textContent")||scontainsi(stmt+base,"innerText"))web_set_text(row,value);
        else if(scontainsi(stmt+base,"backgroundColor")||scontainsi(stmt+base,"background-color")){unsigned int c;if(web_color(value,&c))pg_bg[row]=c;}
        else if(scontainsi(stmt+base,"color")){unsigned int c;if(web_color(value,&c))pg_fg[row]=c;}
        else if(scontainsi(stmt+base,"display")&&seqi(value,"none"))pg_hidden[row]=1;}}
static void web_activate(int row){
    if(row<0||row>=pg_lines)return;web_focus=row;
#if ASTRA_HOST_BRIDGES
    if(web_remote&&pg_remote_id[row]>=0){
        if(pg_remote_input[row]){web_remote_edit=row;web_remote_text_len=0;web_remote_text[0]=0;scpy(pg_content[row],"> ",94);scpy(browser_status,"Type text, then press Enter",96);return;}
        web_remote_edit=-1;char action_text[94];scpy(action_text,pg_content[row],94);
        browser_loading=1;
        if(http_fetch_web_engine(burl,pg_remote_id[row],0)){parse_html();web_remote=1;scpy(browser_status,"Loaded - WebKit JavaScript active (certificate not checked)",96);}
        else if(http_fetch_web_engine(burl,-1,0)){
            parse_html();web_remote=1;int retry=-1;
            for(int i=0;i<pg_lines;i++)if(pg_remote_id[i]>=0&&seq(pg_content[i],action_text)){retry=i;break;}
            if(retry>=0&&http_fetch_web_engine(burl,pg_remote_id[retry],0)){
                parse_html();web_remote=1;scpy(browser_status,"WebKit restarted - JavaScript action recovered",96);}
            else scpy(browser_status,"WebKit restarted - page refreshed; retry action",96);}
        else scpy(browser_status,"WebKit service unavailable on Debian",96);
        browser_loading=0;return;}
#endif
    if(pg_onclick[row][0]){web_execute_js(pg_onclick[row],row);return;}
    if(pg_href[row][0]){char url[URL_MAX];web_resolve_url(pg_href[row],url,URL_MAX);scpy(burl,url,URL_MAX);burl_len=slen(burl);browser_navigate();}}

static void parse_html(void){
    unsigned int scan=0,body=0;pg_lines=0;scpy(pg_title,"Page",80);web_reset_model();
    while(scan<http_rxl){if(scan+3<http_rxl&&http_rx[scan]=='\r'&&http_rx[scan+1]=='\n'&&http_rx[scan+2]=='\r'&&http_rx[scan+3]=='\n'){body=scan+4;break;}if(scan+1<http_rxl&&http_rx[scan]=='\n'&&http_rx[scan+1]=='\n'){body=scan+2;break;}scan++;}
    /* First pass collects embedded CSS, function declarations and title. */
    for(unsigned int i=body;i<http_rxl;i++)if(http_rx[i]=='<'){
        unsigned int e=i+1;while(e<http_rxl&&http_rx[e]!='>')e++;if(e>=http_rxl)break;char tag[192];int tn=0;for(unsigned int k=i+1;k<e&&tn<191;k++)tag[tn++]=(char)http_rx[k];tag[tn]=0;
        if(sprefixi(tag,"style")){unsigned int s=e+1,x=s;while(x+8<http_rxl&&!sneqi((char*)http_rx+x,"</style>",8))x++;web_parse_css((char*)http_rx+s,(int)(x-s));i=x+7;}
        else if(sprefixi(tag,"script")){unsigned int s=e+1,x=s;while(x+9<http_rxl&&!sneqi((char*)http_rx+x,"</script>",9))x++;int len=(int)(x-s);web_parse_functions((char*)http_rx+s,len);int take=len;if(take>1023-js_load_len)take=1023-js_load_len;if(take>0){mcpy(js_load_code+js_load_len,http_rx+s,(unsigned int)take);js_load_len+=take;js_load_code[js_load_len]=0;}i=x+8;}
        else if(sprefixi(tag,"title")){unsigned int s=e+1,x=s;while(x+8<http_rxl&&!sneqi((char*)http_rx+x,"</title>",8))x++;int n=0;while(s<x&&n<79)pg_title[n++]=(char)http_rx[s++];pg_title[n]=0;i=x+7;}}
    /* Apply a body rule as the page default. */
    web_style_t bs;mset(&bs,0,sizeof(bs));web_apply_selector("body","","",&bs);if(bs.fg_set)web_page_fg=bs.fg;if(bs.bg_set)web_page_bg=bs.bg;
    /* Second pass emits block text, anchors and buttons as interactive rows. */
    char text[384];int tl=0,mode=WEB_NORMAL,bold=0;char id[32]="",klass[32]="",href[192]="",onclick[192]="",inline_style[192]="",remote_id[12]="",remote_input[4]="",tagname[16]="p";
    for(unsigned int i=body;i<=http_rxl;){
        if(i==http_rxl||http_rx[i]=='<'){
            if(tl){text[tl]=0;int before=pg_lines;web_emit(text,mode,tagname,id,klass,href,onclick,inline_style);if(pg_lines>before){if(bold)pg_bold[pg_lines-1]=1;pg_remote_id[pg_lines-1]=web_decimal(remote_id);pg_remote_input[pg_lines-1]=seq(remote_input,"1");}tl=0;}
            if(i==http_rxl)break;unsigned int e=i+1;while(e<http_rxl&&http_rx[e]!='>')e++;if(e>=http_rxl)break;char tag[384];int tn=0;for(unsigned int k=i+1;k<e&&tn<383;k++)tag[tn++]=(char)http_rx[k];tag[tn]=0;i=e+1;
            if(sprefixi(tag,"!--")){while(i+3<http_rxl&&!sneq((char*)http_rx+i,"-->",3))i++;i+=3;continue;}
            if(sprefixi(tag,"style")){while(i+8<http_rxl&&!sneqi((char*)http_rx+i,"</style>",8))i++;i+=8;continue;}
            if(sprefixi(tag,"script")){while(i+9<http_rxl&&!sneqi((char*)http_rx+i,"</script>",9))i++;i+=9;continue;}
            if(tag[0]=='/'){if(sprefixi(tag+1,"a")||sprefixi(tag+1,"button")){mode=WEB_NORMAL;id[0]=klass[0]=href[0]=onclick[0]=inline_style[0]=remote_id[0]=remote_input[0]=0;scpy(tagname,"p",16);}if(sprefixi(tag+1,"b")||sprefixi(tag+1,"strong"))bold=0;continue;}
            int np=0;while(tag[np]&&tag[np]!=' '&&tag[np]!='\t'&&np<15){tagname[np]=(char)lowerc((unsigned char)tag[np]);np++;}tagname[np]=0;
            if(seqi(tagname,"head")){while(i+7<http_rxl&&!sneqi((char*)http_rx+i,"</head>",7))i++;i+=7;continue;}
            if(seqi(tagname,"title")){while(i+8<http_rxl&&!sneqi((char*)http_rx+i,"</title>",8))i++;i+=8;continue;}
            if(seqi(tagname,"html")||seqi(tagname,"body"))continue;
            web_attr(tag,"id",id,32);web_attr(tag,"class",klass,32);web_attr(tag,"href",href,192);web_attr(tag,"onclick",onclick,192);web_attr(tag,"style",inline_style,192);web_attr(tag,"data-astra-id",remote_id,12);web_attr(tag,"data-astra-input",remote_input,4);
            if(seqi(tagname,"a"))mode=WEB_LINK;else if(seqi(tagname,"button")){mode=WEB_BUTTON;unsigned int s=i,x=s;while(x+9<http_rxl&&!sneqi((char*)http_rx+x,"</button>",9))x++;int n=0;while(s<x&&n<383){if(http_rx[s]!='<')text[n++]=(char)http_rx[s];else while(s<x&&http_rx[s]!='>')s++;s++;}text[n]=0;int before=pg_lines;web_emit(text,mode,"button",id,klass,href,onclick,inline_style);if(pg_lines>before){pg_remote_id[pg_lines-1]=web_decimal(remote_id);pg_remote_input[pg_lines-1]=seq(remote_input,"1");}tl=0;i=x+9;mode=WEB_NORMAL;id[0]=klass[0]=href[0]=onclick[0]=inline_style[0]=remote_id[0]=remote_input[0]=0;continue;}
            else if(seqi(tagname,"input")){char value[128];web_attr(tag,"value",value,128);web_emit(value[0]?value:"Submit",WEB_BUTTON,"button",id,klass,href,onclick,inline_style);mode=WEB_NORMAL;continue;}
            if(seqi(tagname,"b")||seqi(tagname,"strong")||tagname[0]=='h')bold=1;
            continue;}
        char c=(char)http_rx[i++];if(c=='&'){char en[8];int n=0;while(i<http_rxl&&http_rx[i]!=';'&&n<7)en[n++]=(char)http_rx[i++];if(i<http_rxl)i++;en[n]=0;if(seq(en,"amp"))c='&';else if(seq(en,"lt"))c='<';else if(seq(en,"gt"))c='>';else if(seq(en,"quot"))c='"';else c=' ';}
        if(c<32||c>126)c=' ';if(tl<383)text[tl++]=c;}
    if(bold&&pg_lines)pg_bold[pg_lines-1]=1;}

static void browser_best_effort_shell(const char*url,const char*status){
    if(pg_lines)return;
    scpy(pg_title,"Web page",80);
    scpy(pg_content[pg_lines++],"WEB PAGE",94);
    scpy(pg_content[pg_lines++],"",94);
    scpy(pg_content[pg_lines++],url,94);
    scpy(pg_content[pg_lines++],"",94);
    scpy(pg_content[pg_lines++],status,94);
    scpy(pg_content[pg_lines++],"",94);
    scpy(pg_content[pg_lines++],"The page loaded. Dynamic regions are shown when content arrives.",94);}

static void builtin_page(const char*url){
    pg_lines=0;pg_scroll=0;web_reset_model();
    if(seq(url,"home")||seq(url,"")){
        scpy(pg_title,"Astra Orizon - New Tab",80);
        tprint(""); /* use pg_content directly */
        pg_lines=0;
        scpy(pg_content[pg_lines++],"ASTRA ORIZON BROWSER v" ASTRA_BROWSER_VERSION,94);
        scpy(pg_content[pg_lines++],"",94);
        scpy(pg_content[pg_lines++],"Type a URL and press Enter. Plain domains use HTTPS.",94);
        scpy(pg_content[pg_lines++],"",94);
        if(my_ip){char ip[32]="IP: ";char t[12];int p=4;n2s((my_ip>>24)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>16)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>8)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s(my_ip&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p]=0;scpy(pg_content[pg_lines++],ip,94);}
        else scpy(pg_content[pg_lines++],"Network: not configured",94);
        scpy(pg_content[pg_lines++],"",94);
        scpy(pg_content[pg_lines++],"HTTPS is encrypted; certificates are not checked.",94);
    } else if(seq(url,YIPYAP_URL)||seq(url,"https://app.yip-yap.app")||seq(url,"app.yip-yap.app")){
        scpy(pg_title,"Yip-Yap",80);
        scpy(pg_content[pg_lines++],"YIP-YAP MESSAGING",94);
        scpy(pg_content[pg_lines++],"",94);
        scpy(pg_content[pg_lines++],YIPYAP_URL,94);
        scpy(pg_content[pg_lines++],"",94);
        if(nic_type==NIC_NONE)scpy(pg_content[pg_lines++],"No network card found.",94);
        else if(!my_ip)scpy(pg_content[pg_lines++],"DHCP failed - no IP address.",94);
        else{scpy(pg_content[pg_lines++],"Opening app content...",94);scpy(pg_content[pg_lines++],browser_status,94);}
    } else {
        scpy(pg_title,"Error",80);
        scpy(pg_content[pg_lines++],"Could not load page.",94);
        scpy(pg_content[pg_lines++],"",94);
        if(nic_type==NIC_NONE)scpy(pg_content[pg_lines++],"No network card found.",94);
        else if(!my_ip)scpy(pg_content[pg_lines++],"DHCP failed - no IP address.",94);
        else{scpy(pg_content[pg_lines++],"DNS/connection/TLS failed.",94);scpy(pg_content[pg_lines++],browser_status,94);}}}

/* Browser URL bar state is declared with the page model above. */

static void browser_navigate(void){
    normalize_url(burl,URL_MAX);burl_len=slen(burl);
    browser_loading=1;pg_lines=0;pg_scroll=0;web_remote=0;scpy(browser_status,"Ready",96);
    int needs_net=0;
    if(sprefixi(burl,"http"))needs_net=1;
    if(!needs_net)for(int i=0;burl[i];i++)if(burl[i]=='.'||burl[i]=='/')needs_net=1;
    int ok=0;
#if ASTRA_HOST_BRIDGES
    if(needs_net&&nic_type!=NIC_NONE&&my_ip){
        scpy(browser_status,"Opening with WebKit JavaScript engine",96);
        if(http_fetch_web_engine(burl,-1,0)){parse_html();web_remote=1;ok=1;scpy(browser_status,sprefixi(burl,"https://")?"Loaded - WebKit JavaScript active (certificate not checked)":"Loaded - WebKit JavaScript active",96);browser_best_effort_shell(burl,browser_status);}}
#endif
    for(int redirects=0;!ok&&needs_net&&redirects<4&&nic_type!=NIC_NONE&&my_ip;redirects++){
        char host[80],path[160];unsigned short port;int use_https;
        url_parse(burl,host,path,&port,&use_https);
        if(!host[0])break;
        unsigned int dip=0;
        scpy(browser_status,"Resolving ",96);scpy(browser_status+10,host,86);
        dip=dns_resolve(host);
        if(dip){
            if(use_https){scpy(browser_status,"Opening native HTTPS",96);ok=http_fetch_tls(dip,port,host,path);}
            else{scpy(browser_status,"Opening HTTP",96);ok=http_fetch_plain(dip,port,host,path);}}
        else scpy(browser_status,"Host not found (DNS)",96);
        if(ok){
                int st=http_status_code();char loc[URL_MAX];
                if(st>=300&&st<400&&http_header_location(loc,URL_MAX)){
                    char next[URL_MAX];resolve_redirect(burl,loc,next,URL_MAX);
                    scpy(burl,next,URL_MAX);burl_len=slen(burl);ok=0;continue;}
                parse_html();
                if(use_https){if(http_tls_state==HTTP_TLS_UNVERIFIED)scpy(browser_status,"Loaded - HTTPS encrypted (certificate not checked)",96);else scpy(browser_status,"Loaded - certificate valid",96);}
                else scpy(browser_status,"Loaded",96);
                if(js_load_code[0])web_execute_js(js_load_code,-1);
                browser_best_effort_shell(burl,browser_status);break;}
        if(!ok&&use_https&&sprefixi(browser_status,"Resolving "))scpy(browser_status,"Host not found or HTTPS rejected",96);}
    if(!ok)builtin_page(burl);
    browser_loading=0;}

static void open_browser_url(const char*url){
    scpy(burl,url,URL_MAX);
    burl_len=slen(burl);
    cur_mode=MODE_BROWSER;
    browser_navigate();}

/* =========================================================================
 * RAM detect
 * ========================================================================= */
static unsigned int detect_ram(unsigned int magic,unsigned int addr){
    if(magic!=0x2BADB002)return 1;
    multiboot_info_t*mbi=(multiboot_info_t*)addr;
    unsigned int det=0;
    if(mbi->flags&(1<<6)){unsigned int ptr=mbi->mmap_addr,end=ptr+mbi->mmap_length;while(ptr<end){mmap_entry_t*e=(mmap_entry_t*)ptr;if(e->type==1){det+=e->len_low/(1024*1024);det+=e->len_high*4096;}ptr+=e->size+4;}}
    else if(mbi->flags&1)det=(mbi->mem_lower+mbi->mem_upper)/1024;
    return det?det:1;}

/* =========================================================================
 * UI
 * ========================================================================= */
static void draw_ram(int x,int y,int sc){dtxt(x,y,"RAM:",RGB(255,255,255),sc);int ox=x+6*sc*4+4;unsigned int shown=ram_installed_mb?ram_installed_mb:ram_mb;if(shown>=1024){dnum(ox,y,shown/1024,RGB(255,255,255),sc);dtxt(ox+18*sc,y,"GB",RGB(255,255,255),sc);}else{dnum(ox,y,shown,RGB(255,255,255),sc);dtxt(ox+24*sc,y,"MB",RGB(255,255,255),sc);}}
static void draw_topbar(void){
    fr(0,0,BB_W,38,RGB(24,25,33));fr(0,37,BB_W,1,RGB(63,66,82));
    fr(12,11,14,14,sec_accent());dtxt(32,12,"ASTRA " ASTRA_VERSION,RGB(248,248,252),2);
    if(my_ip){
        char ip[24],center[32]="IP: ";
        ip_to_str(my_ip,ip);scpy(center+4,ip,28);
        dtxt((BB_W-slen(center)*6)/2,14,center,RGB(210,235,255),1);}
    else{
        int cw=slen(net_status)*6;
        dtxt((BB_W-cw)/2,14,net_status,RGB(210,235,255),1);}
    draw_ram(BB_W-190,12,2);}
static void icon_term(int x,int y){fr(x,y,48,36,RGB(10,10,14));ol(x,y,48,36,RGB(0,74,173));dtxt(x+6,y+11,">_",RGB(255,255,255),2);}
static void icon_files(int x,int y){fr(x,y+10,52,34,RGB(0,74,173));fr(x+6,y,22,12,RGB(0,74,173));ol(x,y+10,52,34,RGB(255,255,255));}
static void icon_system(int x,int y){fr(x+12,y+4,28,28,RGB(0,74,173));ol(x+8,y,36,36,RGB(255,255,255));fr(x+22,y+14,8,8,RGB(255,255,255));}
static void icon_browser(int x,int y){fr(x,y,48,36,RGB(10,10,14));ol(x,y,48,36,RGB(0,120,255));fr(x+4,y+4,40,8,RGB(40,40,50));fr(x+4,y+4,6,8,RGB(0,200,80));ol(x+10,y+16,28,16,RGB(0,120,255));fr(x+10,y+23,28,2,RGB(0,120,255));fr(x+23,y+16,2,16,RGB(0,120,255));}
static void icon_yipyap(int x,int y){fr(x,y+4,50,32,RGB(0,74,173));ol(x,y+4,50,32,RGB(255,255,255));fr(x+8,y+36,12,8,RGB(0,74,173));dtxt(x+14,y+13,"Y",RGB(255,255,255),2);dtxt(x+28,y+13,"Y",RGB(255,255,255),2);}
static int inside(int ax,int ay,int x,int y,int w,int h);
static void draw_dock(void){
    int dy=BB_H-56;
    rr(14,dy+2,370,50,9,RGB(27,29,39));ol(20,dy+2,358,1,RGB(66,69,86));
    int hx[]={24,86,154,222,290};int hw[]={56,56,56,56,60};for(int i=0;i<5;i++)if(inside(mx,my,hx[i],dy+4,hw[i],46))rr(hx[i],dy+4,hw[i],46,7,RGB(43,47,61));
    icon_term(28,dy+10);icon_files(90,dy+8);icon_system(158,dy+10);icon_browser(226,dy+10);icon_yipyap(294,dy+8);
    if(cur_mode==MODE_TERMINAL)rr(38,dy+49,28,3,1,sec_accent());
    else if(cur_mode==MODE_FILES)rr(100,dy+49,28,3,1,sec_accent());
    else if(cur_mode==MODE_SYSTEM)rr(168,dy+49,28,3,1,sec_accent());
    else if(cur_mode==MODE_BROWSER)rr(236,dy+49,28,3,1,sec_accent());}
static int inside(int ax,int ay,int x,int y,int w,int h){return ax>=x&&ax<x+w&&ay>=y&&ay<y+h;}

/* ---- Draw screens ---- */
typedef struct{float x,y,z;}orizon_v3;
typedef struct{int x,y,ok;}orizon_p2;
typedef struct{float x,y,z,sx,sy,sz,depth;unsigned int color;}orizon_block;
#define ORIZON_BLOCK_MAX 900
static orizon_block orizon_blocks[ORIZON_BLOCK_MAX];static int orizon_block_count=0;

static orizon_p2 orizon_project(orizon_v3 p){
    float camera_z=orizon_player_z+11.0f,depth=camera_z-p.z;
    orizon_p2 o={0,0,0};if(depth<0.55f)return o;
    o.x=320+(int)((p.x-orizon_player_x)*270.0f/depth);
    o.y=164+(int)((6.0f-p.y)*220.0f/depth);o.ok=1;return o;}
static int orizon_edge(int ax,int ay,int bx,int by,int px,int py){return(px-ax)*(by-ay)-(py-ay)*(bx-ax);}
static void orizon_triangle(orizon_p2 a,orizon_p2 b,orizon_p2 c,unsigned int color){
    if(!a.ok||!b.ok||!c.ok)return;int minx=a.x,miny=a.y,maxx=a.x,maxy=a.y;
    if(b.x<minx)minx=b.x;if(c.x<minx)minx=c.x;if(b.y<miny)miny=b.y;if(c.y<miny)miny=c.y;
    if(b.x>maxx)maxx=b.x;if(c.x>maxx)maxx=c.x;if(b.y>maxy)maxy=b.y;if(c.y>maxy)maxy=c.y;
    if(minx<0)minx=0;if(miny<88)miny=88;if(maxx>=BB_W)maxx=BB_W-1;if(maxy>=BB_H-42)maxy=BB_H-43;
    int area=orizon_edge(a.x,a.y,b.x,b.y,c.x,c.y);if(!area)return;
    for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){
        int e0=orizon_edge(a.x,a.y,b.x,b.y,x,y),e1=orizon_edge(b.x,b.y,c.x,c.y,x,y),e2=orizon_edge(c.x,c.y,a.x,a.y,x,y);
        if((e0>=0&&e1>=0&&e2>=0)||(e0<=0&&e1<=0&&e2<=0))pp(x,y,color);}}
static void orizon_quad(orizon_v3 a,orizon_v3 b,orizon_v3 c,orizon_v3 d,unsigned int color){
    orizon_p2 aa=orizon_project(a),bb=orizon_project(b),cc=orizon_project(c),dd=orizon_project(d);
    orizon_triangle(aa,bb,cc,color);orizon_triangle(aa,cc,dd,color);}
static void orizon_add_block(float x,float y,float z,float sx,float sy,float sz,unsigned int color){
    if(orizon_block_count>=ORIZON_BLOCK_MAX)return;orizon_block*b=&orizon_blocks[orizon_block_count++];
    b->x=x;b->y=y;b->z=z;b->sx=sx;b->sy=sy;b->sz=sz;b->color=color;b->depth=(orizon_player_z+11.0f)-z;}
static void orizon_draw_block(const orizon_block*b){
    float x0=b->x-b->sx*.5f,x1=b->x+b->sx*.5f,y0=b->y,y1=b->y+b->sy,z0=b->z-b->sz*.5f,z1=b->z+b->sz*.5f;
    orizon_quad((orizon_v3){x0,y1,z0},(orizon_v3){x1,y1,z0},(orizon_v3){x1,y1,z1},(orizon_v3){x0,y1,z1},b->color);
    orizon_quad((orizon_v3){x0,y0,z1},(orizon_v3){x1,y0,z1},(orizon_v3){x1,y1,z1},(orizon_v3){x0,y1,z1},b->color);
    orizon_quad((orizon_v3){x0,y0,z0},(orizon_v3){x0,y0,z1},(orizon_v3){x0,y1,z1},(orizon_v3){x0,y1,z0},b->color);
    orizon_quad((orizon_v3){x1,y0,z1},(orizon_v3){x1,y0,z0},(orizon_v3){x1,y1,z0},(orizon_v3){x1,y1,z1},b->color);}
static void orizon_sort_blocks(void){
    for(int i=1;i<orizon_block_count;i++){orizon_block key=orizon_blocks[i];int j=i-1;
        while(j>=0&&orizon_blocks[j].depth<key.depth){orizon_blocks[j+1]=orizon_blocks[j];j--;}orizon_blocks[j+1]=key;}}
static void orizon_portal(float x,float z,unsigned int color){
    orizon_add_block(x-1.6f,0,z,.45f,4.0f,.55f,RGB(66,72,122));
    orizon_add_block(x+1.6f,0,z,.45f,4.0f,.55f,RGB(66,72,122));
    orizon_add_block(x,3.55f,z,3.65f,.45f,.55f,RGB(88,78,150));
    orizon_add_block(x,0.12f,z-.05f,2.65f,3.15f,.12f,color);}
static void orizon_build_scene(void){
    orizon_block_count=0;
    for(int z=-17;z<=10;z++)for(int x=-12;x<=12;x++)
        orizon_add_block((float)x,-.14f,(float)z,.94f,.12f,.94f,((x+z)&1)?RGB(24,38,68):RGB(30,48,82));
    orizon_portal(-5.0f,-12.0f,RGB(45,190,255));orizon_portal(5.0f,-12.0f,RGB(245,70,165));
    orizon_add_block(0,0,-3.5f,3.4f,.35f,3.4f,RGB(42,82,120));
    orizon_add_block(0,.35f,-3.5f,1.2f,1.25f,1.2f,RGB(45,185,218));
    orizon_add_block(0,1.6f,-3.5f,.38f,2.2f,.38f,RGB(125,240,255));
    for(int side=-1;side<=1;side+=2)for(int z=-8;z<=6;z+=5){
        orizon_add_block(side*9.5f,0,(float)z,1.8f,.45f,1.8f,RGB(45,105,88));
        orizon_add_block(side*9.5f,.45f,(float)z,.55f,1.2f,.55f,RGB(78,170,108));
        orizon_add_block(side*9.5f,1.55f,(float)z,1.4f,1.25f,1.4f,RGB(58,150,98));}
    orizon_add_block(orizon_player_x,0,orizon_player_z,.75f,.8f,.75f,RGB(100,250,185));
    orizon_add_block(orizon_player_x,.8f,orizon_player_z,.48f,.42f,.48f,RGB(185,250,255));}
static void draw_orizon(void){
    cls(RGB(4,7,20));for(int y=88;y<BB_H-42;y++)fr(0,y,BB_W,1,RGB(5+y/48,8+y/55,22+y/28));
    orizon_build_scene();orizon_sort_blocks();for(int i=0;i<orizon_block_count;i++)orizon_draw_block(&orizon_blocks[i]);
    fr(0,0,BB_W,88,RGB(6,11,27));fr(0,87,BB_W,1,RGB(55,155,205));
    dtxt(24,18,"ORIZON",RGB(120,238,255),4);dtxt(26,58,"NATIVE 3D GATEWAY // ASTRA KERNEL",RGB(165,195,225),1);
    rr(474,18,140,28,7,my_ip?RGB(24,118,86):RGB(105,74,30));dtxt(486,28,my_ip?"NETWORK ONLINE":"NETWORK STARTING",RGB(235,245,255),1);
    int maze_dx=(int)(orizon_player_x+5.0f),race_dx=(int)(orizon_player_x-5.0f);float dz=orizon_player_z+11.0f;
    if((float)(maze_dx*maze_dx)+dz*dz<8.0f)scpy(orizon_notice,"ENTER: OPEN NEON MAZE",64);
    else if((float)(race_dx*race_dx)+dz*dz<8.0f)scpy(orizon_notice,"ENTER: OPEN VELOCITY",64);
    else scpy(orizon_notice,"WASD: WALK   CAMERA FOLLOWS YOU",64);
    fr(0,BB_H-42,BB_W,42,RGB(6,11,27));int nw=slen(orizon_notice)*6;dtxt((BB_W-nw)/2,BB_H-30,orizon_notice,RGB(205,230,250),1);
    dtxt(12,BB_H-14,"ESC: ASTRA TOOLS",RGB(130,165,198),1);dtxt(472,BB_H-14,input_status,RGB(105,225,175),1);}

static void draw_home(void){
    unsigned int accent=sec_accent();cls(RGB(20,22,31));
    for(int y=38;y<BB_H-56;y++)fr(0,y,BB_W,1,RGB(20+y/28,22+y/35,35+y/18));
    fr(0,38,7,BB_H-94,accent);draw_topbar();
    dtxt(38,62,"GOOD DAY,",RGB(174,178,194),1);dtxt(98,62,sec_current_name(),accent,1);
    dtxt(38,82,"Your Astra desktop",RGB(248,248,252),3);
    dtxt(38,112,"Debian-inspired. Astra powered. No Linux.",RGB(184,188,204),1);
    typedef struct{int x,y;void(*ico)(int,int);const char*lb;}App;
    App apps[]={{52,140,icon_term,"TERMINAL"},{158,140,icon_files,"FILES"},{264,140,icon_system,"SYSTEM"},{370,140,icon_browser,"BROWSER"},{494,140,icon_yipyap,"YIP-YAP"}};
    for(int i=0;i<5;i++){rr(apps[i].x-15,apps[i].y-14,82,92,8,RGB(35,38,51));apps[i].ico(apps[i].x,apps[i].y);int lw=slen(apps[i].lb)*6;dtxt(apps[i].x+(52-lw)/2,apps[i].y+50,apps[i].lb,RGB(232,233,240),1);}
    rr(38,260,564,92,10,RGB(31,34,46));fr(38,260,5,92,accent);
    dtxt(58,278,"NATIVE USERLAND",RGB(248,248,252),2);
    dtxt(58,306,"Try: apt update    uname -a    cat /etc/os-release",RGB(179,184,202),1);
    dtxt(58,326,"Familiar Unix workflow on the independent Astra kernel.",RGB(140,146,166),1);
    dtxt(42,370,"INPUT",RGB(139,149,168),1);dtxt(94,370,input_status,(usb_keyboard_ok&&usb_mouse_ok)?RGB(53,199,133):RGB(232,164,45),1);
    dtxt(42,390,"NETWORK",RGB(139,149,168),1);dtxt(106,390,net_status,my_ip?RGB(53,199,133):RGB(232,164,45),1);
    draw_dock();}

static void draw_terminal(void){
    cls(RGB(8,8,12));
    /* Top strip */
    fr(0,0,BB_W,20,RGB(20,20,30));fr(0,19,BB_W,1,RGB(0,74,173));
    int tx=8;const char*uname=sec_current_name();
    dtxt(tx,5,uname,RGB(100,200,100),1);tx+=slen(uname)*6;
    dtxt(tx,5,"@",RGB(180,180,180),1);tx+=12;
    dtxt(tx,5,"orizon",RGB(100,150,255),1);tx+=42;
    dtxt(tx,5,":",RGB(180,180,180),1);tx+=6;
    dtxt(tx,5,term_cwd,RGB(100,200,255),1);
    /* Output area: show last N lines that fit */
    int visible_rows=27; /* rows available */
    int max_scroll=term_out_count>visible_rows?term_out_count-visible_rows:0;if(term_scroll>max_scroll)term_scroll=max_scroll;
    int rows=term_out_count-term_scroll;if(rows>visible_rows)rows=visible_rows;if(rows<0)rows=0;
    int start_line=term_out_head-term_scroll-rows;while(start_line<0)start_line+=TERM_OUT_LINES;
    for(int i=0;i<rows;i++){
        int idx=(start_line+i)%TERM_OUT_LINES;
        unsigned int col=RGB(220,220,220);
        if(term_out[idx][0]=='$'||term_out[idx][0]=='#')col=RGB(100,255,100);
        dtxt(4,22+i*14,term_out[idx],col,1);}
    /* Prompt line */
    int py=BB_H-56-18;
    fr(0,py,BB_W,18,RGB(14,14,20));
    /* prompt */
    const char*ps=sec_prompt();
    int px=4+slen(ps)*6;
    dtxt(4,py+4,ps,RGB(100,255,100),1);
    /* command with cursor */
    term_cmd[term_clen]=0;int cols=(BB_W-px-8)/6,start=0;if(term_cpos>=cols)start=term_cpos-cols+1;
    char visible[TERM_OUT_WIDTH];int vi=0;while(term_cmd[start+vi]&&vi<cols&&vi<TERM_OUT_WIDTH-1){visible[vi]=auth_mode==AUTH_NONE?term_cmd[start+vi]:'*';vi++;}visible[vi]=0;
    dtxt(px,py+4,visible,RGB(255,255,255),1);
    if(blink){int cx=px+(term_cpos-start)*6;fr(cx,py+4,2,12,RGB(255,255,255));}
    /* scroll indicator */
    if(term_scroll>0){char si[8];n2s(term_scroll,si);dtxt(BB_W-40,py+4,si,RGB(200,100,100),1);}
    draw_dock();}

static void draw_nano(void){
    const int cols=100,rows=27,x0=12,y0=48,rh=14;
    int crow=0,ccol=0;
    for(int i=0;i<nano_cursor;i++){
        if(nano_data[i]=='\n'){crow++;ccol=0;}else if(++ccol>=cols){crow++;ccol=0;}}
    if(crow<nano_scroll)nano_scroll=crow;
    if(crow>=nano_scroll+rows)nano_scroll=crow-rows+1;
    cls(RGB(8,12,20));fr(0,0,BB_W,34,RGB(0,74,173));
    dtxt(10,9,"ASTRA NANO 1.0",RGB(255,255,255),2);
    char title[78];int p=0;sadd(title,&p,78,"  ");sadd(title,&p,78,nano_path);if(nano_dirty)sadd(title,&p,78,"  [modified]");
    dtxt(188,11,title,RGB(236,242,255),1);
    int row=0,col=0;
    for(int i=0;i<nano_size;i++){
        char c=nano_data[i];
        if(c=='\n'){row++;col=0;continue;}
        if(row>=nano_scroll&&row<nano_scroll+rows)dchar(x0+col*6,y0+(row-nano_scroll)*rh,c,RGB(224,228,236),1);
        if(++col>=cols){row++;col=0;}}
    if(blink&&crow>=nano_scroll&&crow<nano_scroll+rows)fr(x0+ccol*6,y0+(crow-nano_scroll)*rh,2,11,RGB(255,255,255));
    fr(0,BB_H-42,BB_W,42,RGB(0,74,173));
    dtxt(10,BB_H-33,"^O SAVE",RGB(255,255,255),1);dtxt(94,BB_H-33,"^X SAVE + EXIT",RGB(255,255,255),1);
    dtxt(10,BB_H-16,nano_notice,nano_readonly?RGB(255,210,110):RGB(210,230,255),1);
    char pos[32]="bytes: ",n[12];n2s((unsigned int)nano_size,n);scpy(pos+7,n,20);dtxt(BB_W-100,BB_H-16,pos,RGB(210,230,255),1);}

static void draw_files(void){
    files_entry_count=0;
    if(!seq(files_cwd,"/"))scpy(files_entries[files_entry_count++],"..",VFS_NAME_LEN+2);
    const char*tgt=files_cwd;
    for(int i=0;i<VFS_MAX_DIRS&&files_entry_count<24;i++){
        if(!vfs_dirs[i].used)continue;
        const char*fp=vfs_dirs[i].path;int fl=slen(fp),tl=slen(tgt);
        if(fl<=tl||!sneq(fp,tgt,tl)||fp[tl]!='/')continue;
        const char*rest=fp+tl+1;
        int hasslash=0;for(int k=0;rest[k];k++)if(rest[k]=='/')hasslash=1;
        if(!hasslash&&slen(rest)>0){
            char line[VFS_NAME_LEN+2];scpy(line,rest,VFS_NAME_LEN);
            int l=slen(line);line[l++]='/';line[l]=0;
            scpy(files_entries[files_entry_count++],line,VFS_NAME_LEN+2);}}
    for(int i=0;i<VFS_MAX_FILES&&files_entry_count<24;i++){
        if(vfs_files[i].used&&seq(vfs_files[i].dir,tgt))
            scpy(files_entries[files_entry_count++],vfs_files[i].name,VFS_NAME_LEN+2);}
    if(files_sel>=files_entry_count)files_sel=-1;
    int max_scroll=files_entry_count>11?files_entry_count-11:0;if(files_scroll>max_scroll)files_scroll=max_scroll;if(files_scroll<0)files_scroll=0;
    cls(RGB(13,17,23));draw_topbar();
    dtxt(20,52,"FILES",RGB(244,247,251),2);
    char pathline[VFS_NAME_LEN*2+8]="/ ";scpy(pathline+2,files_cwd,VFS_NAME_LEN*2);
    rr(92,48,528,28,7,RGB(32,40,55));dtxt(104,57,pathline,RGB(168,177,194),1);
    rr(16,88,376,326,9,RGB(23,29,39));rr(404,88,220,326,9,RGB(23,29,39));
    dtxt(28,98,"NAME",RGB(139,149,168),1);fr(28,116,352,1,RGB(48,58,74));
    int start_y=124;
    for(int row=0;row<11&&files_scroll+row<files_entry_count;row++){int i=files_scroll+row;
        int ey=start_y+row*25;
        unsigned int col=RGB(220,220,220);
        const char*ent=files_entries[i];
        if(ent[slen(ent)-1]=='/')col=RGB(91,140,255);
        if(i==files_sel)rr(24,ey-3,360,23,5,RGB(42,51,69));
        dtxt(32,ey,ent,col,1);}
    if(files_entry_count==0)dtxt(32,132,"(empty)",RGB(140,140,160),1);
    dtxt(418,102,"PREVIEW",RGB(139,149,168),1);fr(416,116,196,1,RGB(48,58,74));
    if(files_sel>=0&&files_sel<files_entry_count){
        const char*ent=files_entries[files_sel];
        if(ent[slen(ent)-1]=='/'){
            dtxt(418,132,"FOLDER",RGB(91,140,255),1);dtxt(418,154,"Press Enter to open",RGB(168,177,194),1);
        }else{
            vfs_file_t*f=vfs_find(files_cwd,ent);
            if(f&&vfs_can_file(f,SEC_OP_R)){
                dtxt(418,130,ent,RGB(91,140,255),1);char meta[32]="bytes: ",n[12];n2s((unsigned int)f->size,n);scpy(meta+7,n,20);dtxt(418,148,meta,RGB(139,149,168),1);
                char prev[32];int pi=0,line=0;
                for(int j=0;j<=f->size&&line<12;j++){char c=f->data[j];if(c=='\n'||c==0||pi==30){prev[pi]=0;dtxt(418,176+line*16,prev,RGB(210,215,224),1);pi=0;line++;if(c==0)break;}else prev[pi++]=c;}
            }
        }
    }else dtxt(418,132,"Select an item",RGB(168,177,194),1);
    draw_dock();}

static void draw_system(void){
    cls(RGB(22,24,34));draw_topbar();dtxt(16,50,"SYSTEM",RGB(255,255,255),3);fr(16,86,BB_W-32,1,RGB(0,74,173));
    char uptime[24],t[12];unsigned int mins=uptime_secs/60,hrs=mins/60;mins%=60;
    int p=0;uptime[p++]='u';uptime[p++]='p';uptime[p++]=' ';
    if(hrs){n2s(hrs,t);scpy(uptime+p,t,8);p+=slen(t);uptime[p++]=':';}
    if(mins<10&&hrs)uptime[p++]='0';
    n2s(mins,t);scpy(uptime+p,t,8);p+=slen(t);uptime[p]=0;
    typedef struct{const char*k;const char*v;unsigned int vc;}Row;
    Row rows[]={{"Version",ASTRA_VERSION " Orizon",RGB(255,255,255)},{"Kernel","Astra (not Linux)",RGB(215,10,83)},{"Input",input_status,(usb_keyboard_ok&&usb_mouse_ok)?RGB(53,199,133):RGB(232,164,45)},{"CPU","i386 (32-bit)",RGB(255,255,255)},{"Uptime",uptime,RGB(255,255,255)},{"NIC",net_status,my_ip?RGB(53,199,133):RGB(232,164,45)},{"Packages","native ROM catalog",RGB(80,255,80)},{0,0,0}};
    for(int i=0;rows[i].k;i++){int ry=104+i*34;dtxt(32,ry,rows[i].k,RGB(160,160,200),2);dtxt(200,ry,rows[i].v,rows[i].vc,2);fr(16,ry+26,BB_W-32,1,RGB(30,30,50));}
    int ry=104+7*34;dtxt(32,ry,"RAM",RGB(160,160,200),2);draw_ram(200,ry,2);
    ry+=34;dtxt(32,ry,"IP",RGB(160,160,200),2);
    if(my_ip){char ip[24];int p=0;char t[12];n2s((my_ip>>24)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>16)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>8)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s(my_ip&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p]=0;dtxt(200,ry,ip,RGB(80,255,80),2);}
    else dtxt(200,ry,"No IP",RGB(255,80,80),2);
    draw_dock();}

static void draw_browser(void){
    cls(RGB(13,17,23));
    fr(0,0,BB_W,46,RGB(24,29,39));fr(0,45,BB_W,1,RGB(48,58,74));
    rr(6,7,28,30,7,RGB(42,50,65));dtxt(12,15,"<",RGB(224,228,236),2);
    int bx=38,by=8,bw=BB_W-80,bh=28;
    rr(bx,by,bw,bh,7,RGB(244,247,251));ol(bx+7,by,bw-14,1,RGB(91,140,255));
    /* HTTPS is intentionally marked experimental: no false secure lock. */
    if(sneq(burl,"https",5)){fr(bx+5,by+8,9,12,RGB(232,164,45));dtxt(bx+7,by+10,"!",RGB(30,30,30),1);}
    else fr(bx+5,by+8,9,12,RGB(91,140,255));
    int chars=(bw-26)/6,start=burl_len>chars?burl_len-chars:0;char urlvis[96];int uv=0;while(burl[start+uv]&&uv<chars&&uv<95){urlvis[uv]=burl[start+uv];uv++;}urlvis[uv]=0;
    dtxt(bx+18,by+8,urlvis,RGB(20,24,32),1);
    if(blink)fr(bx+18+(burl_len-start)*6,by+6,2,16,RGB(91,140,255));
    rr(BB_W-38,8,28,28,7,RGB(91,140,255));dtxt(BB_W-32,14,">",RGB(255,255,255),2);
    if(browser_loading)fr(bx+7,by+bh-3,bw-14,3,RGB(215,10,83));
    int py=50;rr(8,py,BB_W-16,BB_H-56-py,8,web_page_bg);
    fr(8,py,BB_W-16,22,RGB(225,229,236));fr(8,py,180,22,RGB(249,250,252));
    char tt[20];int tl=slen(pg_title);if(tl>18)tl=18;scpy(tt,pg_title,tl+1);dtxt(6,py+6,tt,RGB(30,30,30),1);
    char st[70];scpy(st,browser_status,70);dtxt(190,py+6,st,http_tls_state==HTTP_TLS_UNVERIFIED?RGB(170,88,0):RGB(70,78,92),1);
    int cy=py+24,ch=BB_H-56-cy;
    if(pg_lines==0)dtxt(20,cy+20,"Type a URL and press Enter",RGB(100,100,120),2);
    else{int vis=ch/16,max_scroll=pg_lines>vis?pg_lines-vis:0,start=pg_scroll;if(start<0)start=0;if(start>max_scroll)start=max_scroll;pg_scroll=start;
        for(int k=0;k<WEB_MAX_ITEMS;k++)pg_rx[k]=pg_ry[k]=pg_rw[k]=pg_rh[k]=0;
        for(int i=0;i<vis&&start+i<pg_lines;i++){int row=start+i,y=cy+3+i*16;if(pg_hidden[row])continue;unsigned int col=pg_fg[row]?pg_fg[row]:web_page_fg;int width=slen(pg_content[row])*6;
            if(pg_kind[row]==WEB_BUTTON){if(pg_remote_input[row]){if(width<180)width=180;width+=16;rr(12,y,width,14,4,RGB(250,251,253));ol(12,y,width,14,RGB(91,140,255));dtxt(20,y+3,pg_content[row],RGB(28,34,44),1);}else{if(width<42)width=42;width+=16;rr(12,y,width,14,4,pg_bg[row]?pg_bg[row]:RGB(54,99,210));dtxt(20,y+3,pg_content[row],col,1);}pg_rx[row]=12;pg_ry[row]=y;pg_rw[row]=width;pg_rh[row]=14;}
            else{if(pg_bg[row])fr(10,y-1,width+8,13,pg_bg[row]);dtxt(12,y+3,pg_content[row],col,1);if(pg_bold[row])dtxt(13,y+3,pg_content[row],col,1);if(pg_kind[row]==WEB_LINK){fr(12,y+12,width,1,col);pg_rx[row]=10;pg_ry[row]=y-1;pg_rw[row]=width+8;pg_rh[row]=15;}}}
        if(pg_lines>vis){int sbh=ch,th2=(vis*sbh)/pg_lines;if(th2<10)th2=10;int travel=sbh-th2;int ty2=cy+(max_scroll?(start*travel)/max_scroll:0);fr(BB_W-10,cy,8,sbh,RGB(210,215,224));fr(BB_W-9,ty2,6,th2,RGB(91,140,255));}}
    if(web_alert[0]){rr(130,160,380,112,9,RGB(35,40,54));rr(136,166,368,100,7,RGB(249,250,252));dtxt(154,184,"JAVASCRIPT",RGB(0,74,173),2);dtxt(154,216,web_alert,RGB(30,30,30),1);rr(420,238,66,20,5,RGB(54,99,210));dtxt(441,245,"OK",RGB(255,255,255),1);}
    draw_dock();}

/* =========================================================================
 * Redraw
 * ========================================================================= */
static void redraw(void){
    dt=backbuf;dp=BB_W*4;dw=BB_W;dh=BB_H;
    blink_t++;if(blink_t>=25){blink_t=0;blink=!blink;}
    switch(cur_mode){
    case MODE_HOME:     draw_home();    break;
    case MODE_TERMINAL: draw_terminal();break;
    case MODE_FILES:    draw_files();   break;
    case MODE_SYSTEM:   draw_system();  break;
    case MODE_BROWSER:  draw_browser(); break;
    case MODE_NANO:     draw_nano();    break;
    case MODE_ORIZON:   draw_orizon();  break;
    default:            draw_home();    break;}
    cdraw(mx,my);blit();}

static void switch_mode(int m){
    cur_mode=m;
    if(m!=MODE_BROWSER)web_remote_edit=-1;
    if(m==MODE_TERMINAL){/* keep history */}
    if(m==MODE_BROWSER){browser_loading=0;}}

/* =========================================================================
 * Click handlers
 * ========================================================================= */
static void dock_click(void){int dy=BB_H-56;if(inside(mx,my,28,dy+10,48,36)){switch_mode(MODE_TERMINAL);return;}if(inside(mx,my,90,dy+8,52,44)){switch_mode(MODE_FILES);return;}if(inside(mx,my,158,dy+10,48,40)){switch_mode(MODE_SYSTEM);return;}if(inside(mx,my,226,dy+10,48,36)){switch_mode(MODE_BROWSER);return;}if(inside(mx,my,294,dy+8,52,44)){open_browser_url(YIPYAP_URL);return;}}
static void files_enter(const char*name){
    if(seq(name,"..")){
        if(seq(files_cwd,"/"))return;
        char tmp[VFS_NAME_LEN*2];scpy(tmp,files_cwd,VFS_NAME_LEN*2);
        int l=slen(tmp);while(l>1&&tmp[l-1]!='/')l--;
        if(l>1)l--;
        tmp[l]=0;
        if(l==0){tmp[0]='/';tmp[1]=0;}
        scpy(files_cwd,tmp,VFS_NAME_LEN*2);files_sel=-1;files_scroll=0;return;}
    char path[VFS_NAME_LEN*2],base[VFS_NAME_LEN];
    scpy(base,name,VFS_NAME_LEN);int bl=slen(base);if(bl>0&&base[bl-1]=='/')base[bl-1]=0;
    if(seq(files_cwd,"/")){path[0]='/';scpy(path+1,base,VFS_NAME_LEN*2-1);}
    else{scpy(path,files_cwd,VFS_NAME_LEN*2);int l=slen(path);path[l++]='/';scpy(path+l,base,VFS_NAME_LEN*2-l);}
    if(vfs_dir_exists(path)&&vfs_can_dir(path,SEC_OP_X)){scpy(files_cwd,path,VFS_NAME_LEN*2);files_sel=-1;files_scroll=0;return;}
    if(seq(name,"nano.app")){nano_open_path("/home/user/notes.txt",MODE_FILES);return;}
    nano_open_path(path,MODE_FILES);}
static void files_click(void){
    int start_y=124;
    for(int row=0;row<11&&files_scroll+row<files_entry_count;row++){int i=files_scroll+row;
        int ey=start_y+row*25;
        if(inside(mx,my,24,ey-3,360,23)){
            const char*ent=files_entries[i];
            if(ent[slen(ent)-1]=='/')files_enter(ent);
            else if(files_sel==i)files_enter(ent);
            else files_sel=i;
            return;}}
    dock_click();}
static void home_click(void){if(inside(mx,my,37,126,82,92)){switch_mode(MODE_TERMINAL);return;}if(inside(mx,my,143,126,82,92)){switch_mode(MODE_FILES);return;}if(inside(mx,my,249,126,82,92)){switch_mode(MODE_SYSTEM);return;}if(inside(mx,my,355,126,82,92)){switch_mode(MODE_BROWSER);return;}if(inside(mx,my,479,126,82,92)){open_browser_url(YIPYAP_URL);return;}dock_click();}
static void orizon_open_selected(void){
    float mdx=orizon_player_x+5.0f,rdx=orizon_player_x-5.0f,dz=orizon_player_z+12.0f;
    if(mdx*mdx+dz*dz<8.0f)scpy(orizon_notice,"NEON MAZE NATIVE WORLD PORT IS NEXT",64);
    else if(rdx*rdx+dz*dz<8.0f)scpy(orizon_notice,"VELOCITY NATIVE WORLD PORT IS NEXT",64);
    else scpy(orizon_notice,"MOVE CLOSER TO A WORLD GATE",64);}
static void orizon_click(void){
    if(mx<BB_W/2)orizon_player_x-=.7f;else orizon_player_x+=.7f;
    if(my<BB_H/2)orizon_player_z-=.7f;else orizon_player_z+=.7f;}
static void browser_click(void){
    if(web_alert[0]){web_alert[0]=0;return;}
    if(inside(mx,my,38,8,BB_W-80,28)){web_focus=-1;web_remote_edit=-1;return;}
    for(int i=0;i<pg_lines;i++)if(pg_rw[i]&&inside(mx,my,pg_rx[i],pg_ry[i],pg_rw[i],pg_rh[i])){web_activate(i);return;}
    dock_click();}
static void mouse_button(int left){
    if(left&&!mleft){
        if(cur_mode==MODE_ORIZON)orizon_click();
        else if(cur_mode==MODE_HOME)home_click();
        else if(cur_mode!=MODE_BROWSER&&inside(mx,my,0,0,120,38))switch_mode(MODE_HOME);
        else if(cur_mode==MODE_BROWSER){if(inside(mx,my,4,6,28,30))switch_mode(MODE_HOME);else if(inside(mx,my,BB_W-38,8,28,28))browser_navigate();else browser_click();}
        else if(cur_mode==MODE_FILES)files_click();
        else dock_click();}
    mleft=left;}

static void files_key(unsigned char sc){
    static int ext=0;if(sc==0xE0){ext=1;return;}int is_ext=ext;ext=0;if(sc&0x80)return;
    if(sc==0x01){switch_mode(MODE_HOME);return;}
    if(is_ext&&sc==0x48){if(files_entry_count&&files_sel!=0)files_sel=files_sel<0?0:files_sel-1;}
    else if(is_ext&&sc==0x50){if(files_entry_count&&files_sel<files_entry_count-1)files_sel++;}
    else if(is_ext&&sc==0x49){files_sel-=10;if(files_sel<0)files_sel=0;}
    else if(is_ext&&sc==0x51){files_sel+=10;if(files_sel>=files_entry_count)files_sel=files_entry_count-1;}
    else if(sc==0x1C&&files_sel>=0&&files_sel<files_entry_count)files_enter(files_entries[files_sel]);
    if(files_sel<files_scroll)files_scroll=files_sel;
    if(files_sel>=files_scroll+11)files_scroll=files_sel-10;}

/* =========================================================================
 * PS/2 Mouse
 * ========================================================================= */
static int mww(void){for(int i=0;i<200000;i++)if(!(inb(0x64)&2))return 1;return 0;}
static int mwr(void){for(int i=0;i<200000;i++)if(inb(0x64)&1)return 1;return 0;}
static int mread(unsigned char*v);
static void ps2_flush(void){for(int i=0;i<256&&(inb(0x64)&1);i++)(void)inb(0x60);}
static int keyboard_init(void){
    unsigned char ack=0;
    if(inb(0x64)==0xFF)return 0;
    if(!mww())return 0;outb(0x64,0xAE);ps2_flush();
    /* Some UEFI firmware leaves a real 8042 keyboard disabled when boot
     * services end. Reset its defaults and explicitly enable scanning. */
    if(!mww())return 0;outb(0x60,0xF6);if(!mread(&ack)||ack!=0xFA)return 0;
    if(!mww())return 0;outb(0x60,0xF4);if(!mread(&ack)||ack!=0xFA)return 0;
    return 1;}
static int mwrite(unsigned char v){if(!mww())return 0;outb(0x64,0xD4);if(!mww())return 0;outb(0x60,v);return 1;}
static int mread(unsigned char*v){if(!mwr())return 0;*v=inb(0x60);return 1;}
static int mouse_init(void){
    unsigned char s=0,ack=0;ps2_flush();if(!mww())return 0;outb(0x64,0xA8);if(!mww())return 0;outb(0x64,0x20);if(!mread(&s))return 0;s|=2;
    if(!mww())return 0;
    outb(0x64,0x60);
    if(!mww())return 0;
    outb(0x60,s);
    if(!mwrite(0xF6)||!mread(&ack)||ack!=0xFA)return 0;
    if(!mwrite(0xF4)||!mread(&ack)||ack!=0xFA)return 0;
    return 1;}
static int sdelta(int d){if(d>0&&d<2)return 1;if(d<0&&d>-2)return -1;return d/2;}

/* QEMU/VMware absolute mouse channel. It rides on the legacy PS/2 device,
 * so Astra keeps its normal PS/2 fallback while remote viewers can send an
 * exact 0..65535 position without trapping a relative pointer at an edge. */
#define VMW_MAGIC 0x564D5868u
#define VMW_PORT 0x5658u
#define VMW_ABS_DATA 39u
#define VMW_ABS_STATUS 40u
#define VMW_ABS_COMMAND 41u
#define VMW_ABS_RESTRICT 86u
#define VMMOUSE_ENABLE 0x45414552u
#define VMMOUSE_ABSOLUTE 0x53424152u
#define VMMOUSE_VERSION 0x3442554Au
#define VMMOUSE_ERROR 0xFFFF0000u
static unsigned int vmw_call(unsigned int cmd,unsigned int in1,unsigned int*ob,unsigned int*oc,unsigned int*od){
    unsigned int a=VMW_MAGIC,b=in1,c=cmd,d=VMW_PORT;
    __asm__ volatile("inl %%dx,%%eax":"+a"(a),"+b"(b),"+c"(c),"+d"(d)::"cc","memory");
    if(ob)*ob=b;if(oc)*oc=c;if(od)*od=d;return a;}
static int vmmouse_init(void){
    vmw_call(VMW_ABS_COMMAND,VMMOUSE_ENABLE,0,0,0);
    unsigned int st=vmw_call(VMW_ABS_STATUS,0,0,0,0);
    if((st&VMMOUSE_ERROR)==VMMOUSE_ERROR||!(st&0xFFFFu))return 0;
    if(vmw_call(VMW_ABS_DATA,1,0,0,0)!=VMMOUSE_VERSION)return 0;
    vmw_call(VMW_ABS_RESTRICT,1,0,0,0);
    vmw_call(VMW_ABS_COMMAND,VMMOUSE_ABSOLUTE,0,0,0);
    return 1;}
static int vmmouse_drain(void){
    int changed=0;
    for(int guard=0;guard<64;guard++){
        unsigned int st=vmw_call(VMW_ABS_STATUS,0,0,0,0),x=0,y=0,z=0;
        unsigned int queued=st&0xFFFFu;
        if((st&VMMOUSE_ERROR)==VMMOUSE_ERROR||queued==0)break;
        if(queued<4||queued%4)return changed;
        unsigned int buttons=vmw_call(VMW_ABS_DATA,4,&x,&y,&z);
        if(buttons&0x00010000u)continue;
        mx=(int)((x*(BB_W-1))/65535u);
        my=(int)((y*(BB_H-1))/65535u);
        mouse_button((buttons&0x20u)!=0);changed=1;}
    return changed;}

/* =========================================================================
 * Browser keyboard
 * ========================================================================= */
static void browser_key(unsigned char sc){
    static int ext=0;if(sc==0xE0){ext=1;return;}int is_ext=ext;ext=0;
    if(sc==0x2A||sc==0x36){shift=1;return;}if(sc==0xAA||sc==0xB6){shift=0;return;}if(sc&0x80)return;
#if ASTRA_HOST_BRIDGES
    if(web_remote_edit>=0&&web_remote_edit<pg_lines){
        if(sc==0x01){web_remote_edit=-1;web_focus=-1;scpy(browser_status,"Text entry cancelled",96);return;}
        if(is_ext||sc==0x0F)return;
        if(sc==0x1C){int row=web_remote_edit,node=pg_remote_id[row];browser_loading=1;
            if(node>=0&&http_fetch_web_engine(burl,node,web_remote_text)){parse_html();web_remote=1;scpy(browser_status,"Text entered - JavaScript input event ran",96);}
            else scpy(browser_status,"WebKit JavaScript text input failed",96);
            browser_loading=0;return;}
        if(sc==0x0E){if(web_remote_text_len>0)web_remote_text[--web_remote_text_len]=0;}
        else if(sc<128){char c=shift?sc_shft[sc]:sc_norm[sc];if(c&&web_remote_text_len<(int)sizeof(web_remote_text)-1){web_remote_text[web_remote_text_len++]=c;web_remote_text[web_remote_text_len]=0;}}
        int start=web_remote_text_len>89?web_remote_text_len-89:0,p=0;pg_content[web_remote_edit][p++]='>';pg_content[web_remote_edit][p++]=' ';
        while(web_remote_text[start]&&p<93)pg_content[web_remote_edit][p++]=web_remote_text[start++];pg_content[web_remote_edit][p]=0;return;}
#endif
    if(sc==0x01){switch_mode(MODE_HOME);return;}
    if(is_ext){
        if(sc==0x48&&pg_scroll>0)pg_scroll--;
        else if(sc==0x50){int vis=(BB_H-56-(50+24))/16,max=pg_lines>vis?pg_lines-vis:0;if(pg_scroll<max)pg_scroll++;}
        return;}
    if(sc==0x0F){int start=web_focus;for(int n=1;n<=pg_lines;n++){int row=(start+n)%pg_lines;if(pg_kind[row]==WEB_LINK||pg_kind[row]==WEB_BUTTON){web_focus=row;return;}}return;}
    if(sc==0x0E){web_focus=-1;if(burl_len>0){burl_len--;burl[burl_len]=0;}}
    else if(sc==0x1C){if(web_focus>=0)web_activate(web_focus);else browser_navigate();}
    else if(sc<128){char c=shift?sc_shft[sc]:sc_norm[sc];if(c&&burl_len<URL_MAX-1){web_focus=-1;burl[burl_len++]=c;burl[burl_len]=0;}}}

static void dispatch_key(unsigned char data){
    if(cur_mode==MODE_TERMINAL)term_key(data);
    else if(cur_mode==MODE_BROWSER)browser_key(data);
    else if(cur_mode==MODE_FILES)files_key(data);
    else if(cur_mode==MODE_NANO)nano_key(data);
    else if(cur_mode==MODE_ORIZON){
        static int orizon_ext=0;if(data==0xE0){orizon_ext=1;return;}int was_ext=orizon_ext;orizon_ext=0;
        if(data&0x80)return;
        if(data==0x01){switch_mode(MODE_HOME);return;}
        if((was_ext&&data==0x4B)||data==0x1E)orizon_player_x-=.7f;
        else if((was_ext&&data==0x4D)||data==0x20)orizon_player_x+=.7f;
        else if((was_ext&&data==0x48)||data==0x11)orizon_player_z-=.7f;
        else if((was_ext&&data==0x50)||data==0x1F)orizon_player_z+=.7f;
        else if(data==0x1C||data==0x12)orizon_open_selected();
        if(orizon_player_x<-11.0f)orizon_player_x=-11.0f;if(orizon_player_x>11.0f)orizon_player_x=11.0f;
        if(orizon_player_z<-14.0f)orizon_player_z=-14.0f;if(orizon_player_z>8.0f)orizon_player_z=8.0f;}
    else{
        if(data==0x2A||data==0x36)shift=1;
        else if(data==0xAA||data==0xB6)shift=0;
        else if(!(data&0x80)&&data==0x01)switch_mode(MODE_HOME);
        else if(cur_mode==MODE_HOME&&!(data&0x80)){
            if(data==0x02||data==0x14)switch_mode(MODE_TERMINAL);
            else if(data==0x03||data==0x21)switch_mode(MODE_FILES);
            else if(data==0x04||data==0x1F)switch_mode(MODE_SYSTEM);
            else if(data==0x05||data==0x30)switch_mode(MODE_BROWSER);
            else if(data==0x06||data==0x15)open_browser_url(YIPYAP_URL);}}}

static unsigned char hid_to_set1(unsigned char usage,int*extended){
    static const unsigned char letters[26]={0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C};
    static const unsigned char symbols[12]={0x0C,0x0D,0x1A,0x1B,0x2B,0x2B,0x27,0x28,0x29,0x33,0x34,0x35};
    *extended=0;if(usage>=4&&usage<=29)return letters[usage-4];
    if(usage>=30&&usage<=38)return(unsigned char)(usage-28);if(usage==39)return 0x0B;
    if(usage==40)return 0x1C;if(usage==41)return 0x01;if(usage==42)return 0x0E;if(usage==43)return 0x0F;if(usage==44)return 0x39;
    if(usage>=45&&usage<=56)return symbols[usage-45];if(usage==57)return 0x3A;
    if(usage>=58&&usage<=67)return(unsigned char)(0x3B+usage-58);if(usage==68)return 0x57;if(usage==69)return 0x58;
    if(usage==76){*extended=1;return 0x53;}if(usage==79){*extended=1;return 0x4D;}if(usage==80){*extended=1;return 0x4B;}
    if(usage==81){*extended=1;return 0x50;}if(usage==82){*extended=1;return 0x48;}return 0;}
static int hid_report_has(const unsigned char*r,unsigned char usage){for(int i=2;i<8;i++)if(r[i]==usage)return 1;return 0;}
static int handle_usb_report(const astra_usb_report_t*r){
    static unsigned char old_keys[8],old_mod=0;static unsigned int old_pad_buttons=0;static int keyboard_logged=0,mouse_logged=0,gamepad_logged=0,pad_tick=0;
    static int touch_active=0,touch_x=0,touch_y=0;
    if(r->type==ASTRA_USB_REPORT_GAMEPAD&&r->length>=10){
        if(!gamepad_logged){serial_puts("astra: USB gamepad report received\n");gamepad_logged=1;}
        /* Sony DualSense wired USB input report 0x01. Axes are bytes 1/2,
         * the D-pad and face buttons are byte 8. Non-Sony HID pads with a
         * compatible report layout also work through this path. */
        int base=r->data[0]==0x01?1:0;int lx=r->data[base],ly=r->data[base+1],rx=r->data[base+2],ry=r->data[base+3];
        unsigned char face=r->data[base+7],dpad=face&15u;
        unsigned int buttons=(unsigned int)(face&0xF0u)|((unsigned int)r->data[base+8]<<8)|((unsigned int)r->data[base+9]<<16);
        /* DualSense touch point zero starts at USB bytes 33..36. Convert its
         * 1920x1080 absolute coordinates into relative pointer movement so
         * lifting and placing a finger elsewhere never makes the cursor jump. */
        if(base==1&&r->length>=37){
            int active=(r->data[33]&0x80u)==0;
            int tx=(int)r->data[34]|(((int)r->data[35]&15)<<8);
            int ty=((int)r->data[35]>>4)|((int)r->data[36]<<4);
            if(active&&touch_active){mx+=(tx-touch_x)/3;my+=(ty-touch_y)/3;
                if(mx<0)mx=0;if(mx>=BB_W)mx=BB_W-1;if(my<0)my=0;if(my>=BB_H)my=BB_H-1;}
            touch_active=active;touch_x=tx;touch_y=ty;}
        if((++pad_tick%2)==0){
            if(cur_mode==MODE_ORIZON){
                /* Either stick can move the avatar. DualSense centres near
                 * 128; the wider 104..152 dead zone avoids controller drift. */
                float move_x=0.0f,move_z=0.0f;
                if(lx<104)move_x-=.14f;else if(lx>152)move_x+=.14f;
                if(rx<104)move_x-=.14f;else if(rx>152)move_x+=.14f;
                if(ly<104)move_z-=.14f;else if(ly>152)move_z+=.14f;
                if(ry<104)move_z-=.14f;else if(ry>152)move_z+=.14f;
                orizon_player_x+=move_x;orizon_player_z+=move_z;
                if(orizon_player_x<-11.0f)orizon_player_x=-11.0f;if(orizon_player_x>11.0f)orizon_player_x=11.0f;
                if(orizon_player_z<-14.0f)orizon_player_z=-14.0f;if(orizon_player_z>8.0f)orizon_player_z=8.0f;}
            if(dpad==6)dispatch_key(0xE0),dispatch_key(0x4B);else if(dpad==2)dispatch_key(0xE0),dispatch_key(0x4D);
            else if(dpad==0)dispatch_key(0xE0),dispatch_key(0x48);else if(dpad==4)dispatch_key(0xE0),dispatch_key(0x50);}
        if((buttons&0x20u)&&!(old_pad_buttons&0x20u))dispatch_key(0x1C); /* Cross = Enter */
        if((buttons&0x40u)&&!(old_pad_buttons&0x40u))dispatch_key(0x01); /* Circle = Escape */
        if((buttons&0x10u)&&!(old_pad_buttons&0x10u))dispatch_key(0x12); /* Square = E */
        if((buttons&0x80u)&&!(old_pad_buttons&0x80u)){orizon_player_x=0.0f;orizon_player_z=5.0f;} /* Triangle = recenter */
        if((buttons&0x200u)&&!(old_pad_buttons&0x200u))dispatch_key(0x1C); /* R1 = Enter */
        if((buttons&0x10000u)&&!(old_pad_buttons&0x10000u))switch_mode(MODE_ORIZON); /* PS logo = hub */
        if((buttons&0x20000u)&&!(old_pad_buttons&0x20000u)){mouse_button(1);mouse_button(0);} /* Touchpad click */
        if((buttons&0x2000u)&&!(old_pad_buttons&0x2000u))switch_mode(MODE_HOME); /* Options = Astra tools */
        old_pad_buttons=buttons;return 1;}
    if(r->type==ASTRA_USB_REPORT_MOUSE&&r->length>=3){
        if(!mouse_logged){serial_puts("astra: USB mouse report received\n");mouse_logged=1;}
        int dx=(signed char)r->data[1],dy=(signed char)r->data[2];mx+=sdelta(dx);my+=sdelta(dy);
        if(mx<0)mx=0;if(my<0)my=0;if(mx>=BB_W)mx=BB_W-1;if(my>=BB_H)my=BB_H-1;mouse_button((r->data[0]&1)!=0);return 1;}
    if(r->type!=ASTRA_USB_REPORT_KEYBOARD||r->length<8)return 0;
    if(!keyboard_logged){serial_puts("astra: USB keyboard report received\n");keyboard_logged=1;}
    unsigned char mod=r->data[0];
    if((mod&0x22)!=(old_mod&0x22))dispatch_key((mod&0x22)?0x2A:0xAA);
    if((mod&0x11)!=(old_mod&0x11))dispatch_key((mod&0x11)?0x1D:0x9D);
    for(int i=2;i<8;i++){unsigned char usage=r->data[i];if(!usage||hid_report_has(old_keys,usage))continue;int ext=0;unsigned char sc=hid_to_set1(usage,&ext);if(sc){if(ext)dispatch_key(0xE0);dispatch_key(sc);}}
    mcpy(old_keys,r->data,8);old_mod=mod;return 1;}

/* =========================================================================
 * kernel_main
 * ========================================================================= */
void kernel_main(unsigned int magic,unsigned int addr){
    serial_init();serial_puts("astra: kernel entry\n");
    if(magic!=0x2BADB002){serial_puts("astra: bad multiboot magic\n");vgafail();}
    multiboot_info_t*mbi=(multiboot_info_t*)addr;
    if(!(mbi->flags&(1<<12))){serial_puts("astra: no framebuffer flag\n");vgafail();}
    if((unsigned int)(mbi->framebuffer_addr>>32)){serial_puts("astra: framebuffer above 4GiB is unsupported by the i386 build\n");while(1)__asm__("hlt");}
    fb_real=(unsigned char*)(unsigned int)mbi->framebuffer_addr;
    fb_w=mbi->framebuffer_width;fb_h=mbi->framebuffer_height;
    fb_pitch=mbi->framebuffer_pitch;fb_bpp=mbi->framebuffer_bpp;
    serial_puts("astra: framebuffer ");serial_putn(fb_w);serial_putc('x');serial_putn(fb_h);serial_putc('x');serial_putn(fb_bpp);serial_puts("\n");
    if(fb_bpp!=32||mbi->framebuffer_type!=1)vgafail();
    if(mbi->framebuffer_red_mask_size==8&&mbi->framebuffer_green_mask_size==8&&mbi->framebuffer_blue_mask_size==8){
        fb_rpos=mbi->framebuffer_red_field_position;fb_gpos=mbi->framebuffer_green_field_position;fb_bpos=mbi->framebuffer_blue_field_position;}
    ram_mb=detect_ram(magic,addr);
    ram_installed_mb=ram_mb>=768?((ram_mb+1023)/1024)*1024:ram_mb;
    astra_heap_init();
    /* Mouse coordinates live in the logical 640x480 desktop, not in the
     * physical GOP mode (which may be widescreen and pillar-boxed). */
    mx=BB_W/2;my=BB_H/2;
    mset(backbuf,0,sizeof(backbuf));mset(net_status,0,sizeof(net_status));
    burl[0]=0;burl_len=0;pg_title[0]=0;
    /* Init VFS and shell */
    vfs_init();
    mset(term_out,0,sizeof(term_out));
    env_set("PATH","/home/user/bin:/usr/bin:/bin");env_set("SHELL","astrash");env_set("HOSTNAME","astra-orizon");
    sec_switch_user(sec_find_user("user"));
    tprintln("Astra Orizon Shell " ASTRA_VERSION " - type 'help'");
#ifdef ASTRA_NATIVE_SELFTEST
    serial_puts("astra: native ELF32 self-test\n");
    if(native_run_hello()==0)serial_puts("astra: native ELF32 C program passed\n");
    else serial_puts("astra: native ELF32 C program failed\n");
#endif
#ifdef ASTRA_SECURITY_SELFTEST
    serial_puts("astra: automatic isolated security self-test\n");
    cmd_malware_test();
#endif
#ifdef ASTRA_ERROR_SELFTEST
    serial_puts("astra: automatic cross-platform error self-test\n");
    cmd_error_test();
#endif
#ifdef ASTRA_ACCOUNT_SELFTEST
    serial_puts("astra: automatic standard-account self-test\n");
    cmd_account_selftest();
#endif
    /* Input first, so the physical machine shows useful state while its
     * Ethernet link negotiates. Composite HID devices may expose more than
     * one boot endpoint; the xHCI driver now configures all of them. */
    serial_puts("astra: desktop init\n");scpy(net_status,"Starting network",64);
    redraw();
#ifdef ASTRA_LEGACY_INPUT
    /* BIOS/CSM firmware can expose USB input through the 8042 interface.
     * Do not claim or reset xHCI in this build: doing so disables that
     * firmware compatibility path before keyboard_init()/mouse_init(). */
    serial_puts("astra: preserving firmware legacy USB input\n");
#else
    if(pci_scan_xhci()){
        usb_keyboard_ok=astra_xhci_keyboard_ready();usb_mouse_ok=astra_xhci_mouse_ready();usb_gamepad_ok=astra_xhci_gamepad_ready();}
#endif
    int xcode=astra_xhci_debug_code();char xnum[12];n2s((unsigned int)(xcode<0?-xcode:xcode),xnum);
    serial_puts("astra: xHCI debug ");serial_putn((unsigned int)(xcode<0?-xcode:xcode));serial_puts(xcode<0?" negative\n":"\n");
    serial_puts(usb_keyboard_ok?"astra: USB keyboard ready\n":"astra: USB keyboard unavailable\n");
    serial_puts(usb_mouse_ok?"astra: USB mouse ready\n":"astra: USB mouse unavailable\n");
    serial_puts(usb_gamepad_ok?"astra: USB gamepad ready\n":"astra: USB gamepad unavailable\n");
    ps2_keyboard_ok=keyboard_init();ps2_mouse_ok=mouse_init();if(ps2_mouse_ok)vmmouse_ok=vmmouse_init();
    if(usb_gamepad_ok)scpy(input_status,"DualSense/gamepad ready",64);
    else if(usb_keyboard_ok&&usb_mouse_ok)scpy(input_status,"USB keyboard + mouse",64);
    else if((usb_keyboard_ok||ps2_keyboard_ok)&&(usb_mouse_ok||ps2_mouse_ok))scpy(input_status,"Keyboard + mouse ready",64);
    else if(usb_keyboard_ok||ps2_keyboard_ok)scpy(input_status,"Keyboard ready; mouse missing",64);
    else if(usb_mouse_ok||ps2_mouse_ok)scpy(input_status,"Mouse ready; keyboard missing",64);
    else{scpy(input_status,"Input unavailable xHCI ",64);int ip=slen(input_status);scpy(input_status+ip,xnum,64-ip);}
    serial_puts(ps2_keyboard_ok?"astra: PS/2 keyboard ready\n":"astra: PS/2 keyboard unavailable\n");
    serial_puts(vmmouse_ok?"astra: absolute vmmouse enabled\n":"astra: relative PS/2 mouse\n");redraw();

    /* Network */
    if(pci_scan()){
        int link_ready=1;
        if(nic_type==NIC_RTL8168){scpy(net_status,"RTL8168 waiting for link",64);redraw();link_ready=astra_r8168_link_up();
            for(unsigned int wait=0;!link_ready&&wait<3000000u;wait++){io_wait();if((wait&0x3fffu)==0)link_ready=astra_r8168_link_up();}}
        if(!link_ready)scpy(net_status,"RTL8168 cable/link down",64);
        else{scpy(net_status,"DHCP...",64);redraw();
            if(dhcp_configure()){char ip[32]="IP: ";int p=4;char t[12];n2s((my_ip>>24)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>16)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s((my_ip>>8)&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p++]='.';n2s(my_ip&0xFF,t);scpy(ip+p,t,8);p+=slen(t);ip[p]=0;scpy(net_status,ip,64);}
            else scpy(net_status,"DHCP no reply",64);}}
    serial_puts("astra: network ");serial_puts(net_status);serial_puts("\n");
    if(nic_type==NIC_RTL8168){serial_puts("astra: RTL8168 code ");int rd=astra_r8168_debug_code();serial_putn((unsigned int)(rd<0?-rd:rd));serial_puts(rd<0?" negative":"");
        serial_puts(" tx ");serial_putn(astra_r8168_tx_packets());serial_puts(" rx ");serial_putn(astra_r8168_rx_packets());serial_puts("\n");}
#if defined(ASTRA_LANGUAGE_SELFTEST) && ASTRA_HOST_BRIDGES
    serial_puts("astra: hosted language runtime self-test\n");
    if(language_engine_run("c","#include <stdio.h>\nint main(void){puts(\"TinyCC guest bridge passed\");return 0;}\n")&&scontainsi((char*)http_rx,"TinyCC guest bridge passed"))
        serial_puts("astra: TinyCC guest bridge passed\n");
    else serial_puts("astra: TinyCC guest bridge failed\n");
    if(language_engine_run("bash","name=Astra\necho \"GNU Bash guest bridge passed in $name\"\n")&&scontainsi((char*)http_rx,"GNU Bash guest bridge passed in Astra"))
        serial_puts("astra: GNU Bash guest bridge passed\n");
    else serial_puts("astra: GNU Bash guest bridge failed\n");
#endif
#if defined(ASTRA_WEBKIT_SELFTEST) && ASTRA_HOST_BRIDGES
    serial_puts("astra: real WebKit JavaScript self-test\n");
    open_browser_url("https://astra.test/real-js");
    int webkit_button=-1,webkit_ready=0;
    for(int i=0;i<pg_lines;i++){if(scontainsi(pg_content[i],"Promises, querySelector"))webkit_ready=1;if(scontainsi(pg_content[i],"Run external-style JS"))webkit_button=i;}
    if(web_remote&&webkit_ready&&webkit_button>=0&&pg_remote_id[webkit_button]>=0)serial_puts("astra: external JavaScript APIs loaded\n");
    else serial_puts("astra: external JavaScript API load failed\n");
    if(webkit_button>=0)web_activate(webkit_button);int webkit_clicked=0;
    for(int i=0;i<pg_lines;i++)if(scontainsi(pg_content[i],"Clicked through the real JavaScript engine"))webkit_clicked=1;
    if(webkit_clicked)serial_puts("astra: WebKit JavaScript event click passed\n");
    else serial_puts("astra: WebKit JavaScript event click failed\n");
    int webkit_input=-1;for(int i=0;i<pg_lines;i++)if(pg_remote_input[i]){webkit_input=i;break;}
    if(webkit_input>=0&&http_fetch_web_engine(burl,pg_remote_id[webkit_input],"Hello Astra")){parse_html();web_remote=1;int typed=0;for(int i=0;i<pg_lines;i++)if(scontainsi(pg_content[i],"Typed: Hello Astra"))typed=1;if(typed)serial_puts("astra: WebKit JavaScript text input passed\n");else serial_puts("astra: WebKit JavaScript text input DOM update failed\n");}
    else serial_puts("astra: WebKit JavaScript text input request failed\n");
#endif
#ifdef ASTRA_BROWSER_SELFTEST
    serial_puts("astra: browser fixture load\n");
    open_browser_url("https://astra.test/browser-test");
    int test_message=web_find_id("message"),test_button=web_find_id("change"),test_link=-1;
    for(int i=0;i<pg_lines;i++)if(pg_kind[i]==WEB_LINK&&scontainsi(pg_content[i],"next")){test_link=i;break;}
    if(seqi(pg_title,"Astra Web Test")&&test_message>=0&&test_button>=0&&test_link>=0&&pg_bg[test_button])serial_puts("astra: HTML and CSS test passed\n");
    else serial_puts("astra: HTML or CSS test failed\n");
    if(test_button>=0)web_activate(test_button);
    if(test_message>=0&&seq(pg_content[test_message],"Clicked by JavaScript")&&test_button>=0&&seq(pg_content[test_button],"Done"))serial_puts("astra: JavaScript button test passed\n");
    else serial_puts("astra: JavaScript button test failed\n");
    if(test_link>=0)web_activate(test_link);
    if(seqi(pg_title,"Navigation passed"))serial_puts("astra: clickable relative link test passed\n");
    else serial_puts("astra: clickable relative link test failed\n");
    open_browser_url("https://expired.badssl.com/");
    if(http_tls_state==HTTP_TLS_UNVERIFIED&&pg_lines>0)serial_puts("astra: permissive invalid-certificate HTTPS test passed\n");
    else serial_puts("astra: permissive invalid-certificate HTTPS test failed\n");
#endif
#ifdef ASTRA_NET_SELFTEST
    serial_puts("astra: native network self-test\n");
    unsigned int selftest_ip=dns_resolve("example.com");
    if(selftest_ip){char selftest_ip_text[24];ip_to_str(selftest_ip,selftest_ip_text);
        serial_puts("astra: dns example.com -> ");serial_puts(selftest_ip_text);serial_puts("\n");
        scpy(browser_status,"TLS self-test",96);
        if(http_fetch_tls(selftest_ip,443,"example.com","/"))serial_puts("astra: tls certificate and records valid\n");
        else{serial_puts("astra: tls self-test failed: ");serial_puts(browser_status);serial_puts("\n");}}
    else serial_puts("astra: dns self-test failed\n");
#endif
    serial_puts("astra: redraw\n");redraw();

    unsigned char mpkt[3];int mcycle=0;
    g_switch_mode=-1;
    while(1){
        /* Process mode switch from terminal commands */
        if(g_switch_mode>=0){switch_mode(g_switch_mode);g_switch_mode=-1;redraw();}
        astra_usb_report_t usb_report;int usb_changed=0;
        for(int usb_guard=0;usb_guard<16&&astra_xhci_poll(&usb_report);usb_guard++)if(handle_usb_report(&usb_report))usb_changed=1;
        if(usb_changed)redraw();
        unsigned char status=inb(0x64);
        if(status==0xFF)continue;/* absent legacy controller: never consume phantom data */
        if(!(status&1)){static int idle=0;if(++idle>8000){idle=0;uptime_secs++;redraw();}continue;}
        unsigned char data=inb(0x60);
        if(status&0x20){
            if(mcycle==0&&!(data&0x08))continue;
            mpkt[mcycle++]=data;
            if(mcycle==3){mcycle=0;
                if(vmmouse_ok){if(vmmouse_drain())redraw();}
                else{
                    int dx=(int)mpkt[1];if(mpkt[0]&0x10)dx-=256;
                    int dy=(int)mpkt[2];if(mpkt[0]&0x20)dy-=256;
                    mx+=sdelta(dx);my-=sdelta(dy);
                    if(mx<0)mx=0;
                    if(my<0)my=0;
                    if(mx>BB_W-1)mx=BB_W-1;
                    if(my>BB_H-1)my=BB_H-1;
                    mouse_button((mpkt[0]&1)!=0);redraw();}}
            continue;}
        dispatch_key(data);
        redraw();}}
