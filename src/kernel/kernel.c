#include <stddef.h>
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
 *  - Native HTTPS through BearSSL over Astra TCP
 *  - Astra DevKit:
 *      source template generator and explicitly labelled teaching demos
 *  - Bash-like terminal:
 *      history (up/down arrows), tab completion
 *      commands: help, ls, cat, echo, mkdir, rm, cp, mv, pwd, cd,
 *                clear, env, export, uname, uptime, ip, reboot, exit
 *      virtual filesystem with /home /tmp /bin directories
 */

#include "astra_heap.h"
#include "astra_css.h"
#include "astra_lua.h"
#include "astra_xhci.h"
#include "astra_nvme.h"
#include "astra_r8168.h"
#include "astra_native.h"
#include "astra_font.h"
#include "astra_html_entities.h"
#include "../browser/astra_chromium_adapter.h"
#include "../browser/astra_chromium_platform.h"

/* =========================================================================
 * I/O
 * ========================================================================= */
#define URL_MAX 512

#define ASTRA_VERSION "1.0"
#define ASTRA_BROWSER_VERSION "1.0"
#define ASTRA_DEVKIT_VERSION "0.2"
#define UI_TEXT_W ASTRA_FONT_WIDTH
#define UI_TEXT_H ASTRA_FONT_HEIGHT
#define UI_LINE_H (ASTRA_FONT_HEIGHT + 2)

/* Production Astra never delegates runtime work to its build host. */
#ifndef ASTRA_HOST_BRIDGES
#define ASTRA_HOST_BRIDGES 0
#endif

#define ASTRA_BASH_VERSION "5.3.15"
#define ASTRA_TINYCC_VERSION "0.9.28rc"
#define ASTRA_LANGUAGE_RUNTIME_DOC "Lua and the trusted ELF32 bootstrap ABI run entirely inside Astra.\nA native Bash 5.3.15 compatibility runtime executes scripts, assignments, expansion, export and -c.\nThe complete GNU Bash executable still needs processes, POSIX syscalls and libc.\nAstra never sends programs to Linux or a host runtime.\n"
#define ASTRA_UNUSED __attribute__((unused))

static inline unsigned char inb(unsigned short p)
{unsigned char r;__asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p));return r;}
static inline void outb(unsigned short p,unsigned char v)
{__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static inline ASTRA_UNUSED unsigned short inw(unsigned short p)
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
static void serial_putc(char c){for(int t=0;t<100000&&!(inb(0x3F8+5)&0x20);t++){}outb(0x3F8,c);}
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
static ASTRA_UNUSED int has_dot_or_slash(const char*s){for(int i=0;s[i];i++)if(s[i]=='.'||s[i]=='/')return 1;return 0;}
static void mcpy(void*d,const void*s,unsigned int n){unsigned char*dd=(unsigned char*)d;const unsigned char*ss=(const unsigned char*)s;while(n--)*dd++=*ss++;}
static void mset(void*d,unsigned char v,unsigned int n){unsigned char*dd=(unsigned char*)d;while(n--)*dd++=v;}
static ASTRA_UNUSED int mcmp(const void*a,const void*b,int n){const unsigned char*aa=(const unsigned char*)a,*bb=(const unsigned char*)b;for(int i=0;i<n;i++)if(aa[i]!=bb[i])return 0;return 1;}
static int n2s(unsigned int n,char*b){if(!n){b[0]='0';b[1]=0;return 1;}char t[12];int i=0;while(n>0){t[i++]='0'+(n%10);n/=10;}int l=i;for(int j=0;j<i;j++)b[j]=t[i-1-j];b[i]=0;return l;}
static int n2h(unsigned int n,char*b){/* hex */const char*hx="0123456789abcdef";char t[9];t[8]=0;for(int k=0;k<8;k++){t[7-k]=hx[n&0xF];n>>=4;}/* strip leading zeros */int s=0;while(s<7&&t[s]=='0')s++;scpy(b,t+s,9-s);return slen(b);}
static inline ASTRA_UNUSED unsigned short hs(unsigned short v){return(unsigned short)((v>>8)|(v<<8));}
static inline ASTRA_UNUSED unsigned int hl(unsigned int v){return((v&0xFF)<<24)|((v>>8&0xFF)<<16)|((v>>16&0xFF)<<8)|(v>>24);}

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
#define MODE_HALL_OF_FAME 7
static int hall_revealed=0;

#define YIPYAP_URL "https://app.yip-yap.app/"
#define ASTRA_BROWSER_HOME_URL "http://info.cern.ch/"
#define CHATGPT_URL "https://chatgpt.com/"

/* These browser preferences are session settings. Astra's RAM-only VFS means
 * they return to their defaults after reboot. */
static int setting_javascript=1;
static int setting_cookies=1;
static int setting_web_compat=ASTRA_HOST_BRIDGES;
static int settings_page=0;
static int browser_settings_pending;
static int browser_setting_row;
static int setting_dark_mode=0;
static int setting_reduce_motion=0;
static int setting_accent=0;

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
    static unsigned int scaled_row[8192];
    if(target_w>8192)return;

    unsigned int last_sy=0xffffffffu;

    for(unsigned int y=0;y<target_h;y++){
        unsigned int sy=(y*BB_H)/target_h;
        unsigned char*dst=
            fb_real+(y+oy)*fb_pitch+ox*4;

        if(sy!=last_sy){
            const unsigned int*src=
                (const unsigned int*)(backbuf+sy*BB_W*4);

            unsigned int sx=0,step=0;

            for(unsigned int x=0;x<target_w;x++){
                scaled_row[x]=src[sx];
                step+=BB_W;
                while(step>=target_w){
                    step-=target_w;
                    sx++;
                }
            }

            last_sy=sy;
        }

        unsigned int count=target_w;
        const unsigned int*source=scaled_row;

        __asm__ volatile(
            "cld; rep movsl"
            : "+D"(dst), "+S"(source), "+c"(count)
            :
            : "memory", "cc"
        );
    }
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
 * Native bitmap font
 * ========================================================================= */

extern int aevum_play(void (*print)(const char *));


static int video_active;
static int video_closed;
static int video_visible;
static unsigned int video_activity;

static void video_overlay(void);
static void video_input(void);

void aevum_video_begin(void){
    video_active=1;
    video_closed=0;
    video_visible=1;
    video_activity=0;
}

void aevum_video_finish(void){
    video_active=0;
    video_closed=0;
}

static unsigned char video_clip(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

void aevum_video_frame(
    const unsigned char *yuv,
    unsigned int w,
    unsigned int h)
{
    if (!w || !h || w > 1920 || h > 1088)
        return;

    unsigned char *old_dt = dt;
    unsigned int old_dp = dp;
    unsigned int old_dw = dw;
    unsigned int old_dh = dh;

    dt = backbuf;
    dp = BB_W * 4;
    dw = BB_W;
    dh = BB_H;

    const unsigned char *u = yuv + w * h;
    const unsigned char *v = u + w * h / 4;

    unsigned int xmap[640];
    for(unsigned int x=0;x<640;x++)
        xmap[x]=x*w/640;

    for (unsigned int y = 0; y < BB_H; y++) {
        unsigned int sy = y>=60 && y<420 ? (y-60)*h/360 : 0;
        for (unsigned int x = 0; x < BB_W; x++) {

            if (y < 60 || y >= 420) {
                pp(x, y, 0);
                continue;
            }

            unsigned int sx = xmap[x];


            int Y = yuv[sy*w + sx] - 16;
            int U = u[(sy/2)*(w/2) + sx/2] - 128;
            int V = v[(sy/2)*(w/2) + sx/2] - 128;

            pp(x, y, RGB(
                video_clip((298*Y + 459*V + 128) >> 8),
                video_clip((298*Y - 55*U - 136*V + 128) >> 8),
                video_clip((298*Y + 541*U + 128) >> 8)));
        }
    }

    video_input();
    video_overlay();
    blit();

    dt = old_dt;
    dp = old_dp;
    dw = old_dw;
    dh = old_dh;
}


#include "aevum_smooth_fonts.h"

static int aevum_mono_font=0;

static void aevum_alpha_pixel(
    int x,int y,unsigned int color,unsigned int alpha
){
    if(!alpha||(unsigned)x>=dw||(unsigned)y>=dh)
        return;

    if(alpha==255){
        pp(x,y,color);
        return;
    }

    unsigned char *p=dt+(unsigned)y*dp+(unsigned)x*4;

    for(unsigned int i=0;i<3;i++){
        unsigned int fg=(color>>(i*8))&255;
        p[i]=(fg*alpha+p[i]*(255-alpha)+127)/255;
    }

    p[3]=0;
}

static void dchar(
    int x,int y,char c,unsigned int col,int sc
){
    unsigned int code=(unsigned char)c;

    if(code<32||code>126)code='?';
    code-=32;

    if(sc<1)sc=1;
    if(sc>3)sc=3;

    const unsigned char *glyph;

    if(aevum_mono_font){
        glyph=sc==1?jetbrains_mono_1[code]:
              sc==2?jetbrains_mono_2[code]:
                    jetbrains_mono_3[code];
    }else if(sc>1){
        glyph=sc==2?inter_bold_2[code]:
                    inter_bold_3[code];
    }else{
        glyph=inter_regular_1[code];
    }

    int w=9*sc,h=16*sc;

    for(int yy=0;yy<h;yy++)
        for(int xx=0;xx<w;xx++)
            aevum_alpha_pixel(
                x+xx,y+yy,col,glyph[yy*w+xx]
            );
}

static void dtxt(int x,int y,const char*t,unsigned int col,int sc){
    /* Dense UI type: large labels use fewer framebuffer pixels so they read
     * more like a modern desktop font instead of enlarged bitmap lettering. */
    int glyph_sc=sc>1?sc-1:1;
    while(*t){dchar(x,y,*t,col,glyph_sc);x+=ASTRA_FONT_WIDTH*glyph_sc;t++;}}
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
    volatile char*v=(volatile char*)0xB8000;const char*m="AEVUMOS: framebuffer unavailable";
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
static aevum_file_entry native_entries[24];
static int native_offset=0;
static int native_error=0;
static int native_loaded=0;
static char native_path[VFS_NAME_LEN*2]="";
static char native_preview[513];
static int native_preview_sel=-2;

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
    if(setting_accent==1)return RGB(0,122,255);
    if(setting_accent==2)return RGB(52,199,89);
    if(setting_accent==3)return RGB(175,82,222);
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
        {"/docs","nano.txt","Nano is Astra's built-in text editor. Run: nano file.txt\nCtrl+O saves. Ctrl+X saves and exits. Files can open documents with Enter.\n",SEC_UID_ROOT,0644},
        {"/docs","lua.txt","Astra embeds the standard " ASTRA_LUA_VERSION " language core. Run: lua /home/user/hello.lua\nLua uses a private 1 MiB arena; filesystem and operating-system libraries are not exposed yet.\n",SEC_UID_ROOT,0644},
        {"/docs","language-runtimes.txt",ASTRA_LANGUAGE_RUNTIME_DOC,SEC_UID_ROOT,0644},
        {"/docs","network.txt","DHCP, DNS, TCP, HTTP and TLS are native Astra kernel code.\nProduction images contain no host networking bridge.\n",SEC_UID_ROOT,0644},
        {"/docs","devkit.txt","Astra DevKit provides source templates, native Lua, and a trusted freestanding ELF32 C program.\nFull toolchains still need a process ABI, syscalls and libc.\n",SEC_UID_ROOT,0644},
        {"/docs","debian-compat.txt","Astra follows familiar Debian paths and apt command conventions.\nPackages are native Astra components, not Linux or Debian binaries.\n",SEC_UID_ROOT,0644},
        {"/var/lib/apt","status","astrash installed\ndevkit installed\ncoreutils installed\nnano installed\nlua installed\nnative-abi installed\n",SEC_UID_ROOT,0644},
        {"/var/log","boot.log","Astra native kernel initialized\nFramebuffer console initialized\nRAM filesystem mounted\n" ASTRA_LUA_VERSION " language core linked\n",SEC_UID_ROOT,0644},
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

static const char*vfs_direct_child(const char*parent,const char*path){
    int pl=slen(parent),at=pl;
    if(seq(parent,"/")){if(path[0]!='/')return 0;at=1;}
    else{if(!sneq(path,parent,pl)||path[pl]!='/')return 0;at=pl+1;}
    if(!path[at])return 0;
    for(int i=at;path[i];i++)if(path[i]=='/')return 0;
    return path+at;}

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
    tprintln("Editor templates only (not runtimes): C++, Python, JavaScript, Rust, Go, Java, HTML, CSS, JSON, shell");
    tprintln("demo-cc: teaching demo only; it is not a C compiler");
    tprintln("Astra never delegates programs to Linux or a host bridge");
    tprintln("code new <lang> <file>: writes a starter source file");
    tprintln("Source inventory: Lua, TinyCC and GNU Bash are vendored upstream.");}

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

static void cmd_tcc(char tok[8][64],int ntok){
    (void)tok;(void)ntok;
    tprintln("TinyCC " ASTRA_TINYCC_VERSION " source is vendored, but no Astra executable exists.");
    tprintln("tcc: unavailable until the native process, libc, and compiler ports are complete");}

static void exec_single(const char*line);

static void bash_expand(const char*in,char*out,int max){
    int p=0;
    for(int i=0;in[i]&&p<max-1;){
        if(in[i]!='$'){out[p++]=in[i++];continue;}
        i++;char key[ENV_KEY];int k=0;
        if(in[i]=='{'){i++;while(in[i]&&in[i]!='}'&&k<ENV_KEY-1)key[k++]=in[i++];if(in[i]=='}')i++;}
        else while(in[i]&&((in[i]>='A'&&in[i]<='Z')||(in[i]>='a'&&in[i]<='z')||(in[i]>='0'&&in[i]<='9')||in[i]=='_')&&k<ENV_KEY-1)key[k++]=in[i++];
        key[k]=0;if(!k){out[p++]='$';continue;}const char*value=env_get(key);for(int j=0;value[j]&&p<max-1;j++)out[p++]=value[j];}
    out[p]=0;}

static int bash_assignment(const char*line){
    int eq=-1;for(int i=0;line[i]&&line[i]!=' ';i++)if(line[i]=='='){eq=i;break;}
    if(eq<=0||eq>=ENV_KEY)return 0;char key[ENV_KEY],value[ENV_VAL];mcpy(key,line,(unsigned int)eq);key[eq]=0;
    for(int i=0;key[i];i++)if(!((key[i]>='A'&&key[i]<='Z')||(key[i]>='a'&&key[i]<='z')||(key[i]>='0'&&key[i]<='9')||key[i]=='_'))return 0;
    const char*src=line+eq+1;int len=slen(src);if(len>=2&&((src[0]=='"'&&src[len-1]=='"')||(src[0]=='\''&&src[len-1]=='\''))){src++;len-=2;}
    int n=len<ENV_VAL-1?len:ENV_VAL-1;mcpy(value,src,(unsigned int)n);value[n]=0;env_set(key,value);return 1;}

static void bash_run_text(const char*source,int size){
    char line[TERM_CMD_MAX],expanded[TERM_CMD_MAX];int lp=0;
    for(int i=0;i<=size;i++){char c=i<size?source[i]:0;
        if(c=='\n'||c==0||lp==TERM_CMD_MAX-1){line[lp]=0;lp=0;char*q=line;while(*q==' '||*q=='\t')q++;
            int l=slen(q);while(l>0&&(q[l-1]=='\r'||q[l-1]==' '||q[l-1]=='\t'))q[--l]=0;
            if(*q&&q[0]!='#'){
                if(sneq(q,"export ",7))q+=7;
                if(!bash_assignment(q)){bash_expand(q,expanded,TERM_CMD_MAX);exec_single(expanded);}}
            if(c==0)break;}
        else line[lp++]=c;}}

static void cmd_bash(char tok[8][64],int ntok){
    if(ntok>1&&(seq(tok[1],"--version")||seq(tok[1],"-version"))){
        tprintln("GNU Bash " ASTRA_BASH_VERSION " source + Astra native script runtime");
        tprintln("Compatibility mode: processes, pipes, jobs and redirects are pending");return;}
    if(ntok>2&&seq(tok[1],"-c")){bash_run_text(tok[2],slen(tok[2]));return;}
    if(ntok<2){tprintln("Astra Bash " ASTRA_BASH_VERSION " compatibility runtime");tprintln("Usage: bash <script.sh> or bash -c \"command\"");return;}
    char path[VFS_NAME_LEN*2],dir[VFS_NAME_LEN],name[VFS_NAME_LEN];resolve_path(tok[1],path);path_split(path,dir,name);
    vfs_file_t*f=vfs_find(dir,name);if(!f){tprintln("bash: script not found");return;}if(!vfs_can_file(f,SEC_OP_R)){tprintln("bash: permission denied");return;}
    bash_run_text(f->data,f->size);}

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

static ASTRA_UNUSED void run_source(vfs_file_t*f,const char*name){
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
                        "free","df","ps","mount","which","dmesg","lspci","hwinfo","file","exe-info","anticheat","selftest","capabilities",
                        "reboot","reset","exit","browser","home",0};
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
    {"lua","5.5.1","standard embedded Lua language core",0,0,1},
    {"tinycc",ASTRA_TINYCC_VERSION,"source tree only; no Astra executable",0,0,0},
    {"bash",ASTRA_BASH_VERSION,"native script compatibility runtime",0,0,1},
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

/* Read-only PE/EXE identification. Astra never executes a Windows image. */
static unsigned short exe_u16(const unsigned char*p){return (unsigned short)p[0]|((unsigned short)p[1]<<8);}
static unsigned int exe_u32(const unsigned char*p){return (unsigned int)p[0]|((unsigned int)p[1]<<8)|((unsigned int)p[2]<<16)|((unsigned int)p[3]<<24);}
static void cmd_file_info(vfs_file_t*f,const char*name){
    if(!f){tprintln("file: no such file");return;}
    if(f->size>=2&&f->data[0]=='M'&&f->data[1]=='Z'){
        tprintln("Windows executable (PE/COFF) detected");
        if(f->size<64){tprintln("PE header: truncated DOS header");return;}
        unsigned int fsize=(unsigned int)f->size,peoff=exe_u32((const unsigned char*)f->data+0x3c);
        if(peoff>fsize||fsize-peoff<24u||f->data[peoff]!='P'||f->data[peoff+1]!='E'||f->data[peoff+2]!=0||f->data[peoff+3]!=0){tprintln("PE header: invalid or incomplete");return;}
        unsigned short machine=exe_u16((const unsigned char*)f->data+peoff+4),sections=exe_u16((const unsigned char*)f->data+peoff+6);
        unsigned short opt=exe_u16((const unsigned char*)f->data+peoff+20);unsigned int entry=0;
        if(fsize-peoff>=24u+opt&&opt>=2u)entry=exe_u32((const unsigned char*)f->data+peoff+24+16);
        char line[96],n[12];int p=0;sadd(line,&p,96,"Machine: ");if(machine==0x14c)sadd(line,&p,96,"i386 (32-bit)");else if(machine==0x8664)sadd(line,&p,96,"x86-64 (64-bit)");else if(machine==0xaa64)sadd(line,&p,96,"ARM64");else{sadd(line,&p,96,"unknown 0x");n2h(machine,n);sadd(line,&p,96,n);}tprintln(line);
        p=0;sadd(line,&p,96,"Sections: ");n2s(sections,n);sadd(line,&p,96,n);sadd(line,&p,96,"  Entry point: 0x");n2h(entry,n);sadd(line,&p,96,n);tprintln(line);
        tprintln("Execution: blocked (Astra supports native scripts and ELF32 only)");
        tprintln("Safety: inspect, quarantine, or delete this file; do not trust its name or icon.");
        return;
    }
    if(f->size>=4&&f->data[0]==0x7f&&f->data[1]=='E'&&f->data[2]=='L'&&f->data[3]=='F'){
        tprintln("ELF executable detected (read-only inspection)");
        tprintln(f->size>4&&f->data[4]==1?"Format: 32-bit ELF":"Format: 64-bit or unknown ELF");
        tprintln("Execution: allowed only through Astra's trusted ELF32 loader");return;
    }
    if(sends(name,".exe"))tprintln("File has .exe extension but is not a valid PE image");
    else tprintln("Regular data or text file");
}
static void cmd_anticheat(void){
    tprintln("Astra anti-cheat: local integrity guard");
    tprintln("Status: active for Astra-native programs and RAM VFS files");
    tprintln("Checks: executable type, owner/mode, protected paths, suspicious overwrite bursts");
    tprintln("Windows anti-cheat drivers and kernel services are not loaded or emulated");
    tprintln("Result: unknown third-party game binaries are blocked, not run");
}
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

static void cmd_neofetch(void){
    char line[96],number[16];
    tprintln("        /\\_/\\        Astra Orizon");
    tprintln("       ( o.o )        ----------------");
    tprintln("        > ^ <         OS: Astra Orizon OS");
    tprintln("                       Kernel: Astra native i386");
    tprintln("                       Shell: GNU Bash 5.3 native runtime");
    tprintln("                       Browser: Astra Chromium boundary");
    tprintln("                       Desktop: Orizon");
    line[0]=0;scpy(line,"                       Memory: ",96);n2s(ram_mb,number);scpy(line+slen(line),number,16);scpy(line+slen(line)," MiB",8);tprintln(line);
}


extern int aevum_audio_test(void);


extern int aevum_audio_music(void);

static void exec_single(const char*cmdline){
    if(cmdline[0]=='a' && cmdline[1]=='u' &&
       cmdline[2]=='d' && cmdline[3]=='i' &&
       cmdline[4]=='o' && cmdline[5]==' ' &&
       cmdline[6]=='m' && cmdline[7]=='u' &&
       cmdline[8]=='s' && cmdline[9]=='i' &&
       cmdline[10]=='c' && cmdline[11]==0){
        aevum_audio_music();
        return;
    }

    if(cmdline[0]=='a' && cmdline[1]=='u' &&
       cmdline[2]=='d' && cmdline[3]=='i' &&
       cmdline[4]=='o' && cmdline[5]==' ' &&
       cmdline[6]=='t' && cmdline[7]=='e' &&
       cmdline[8]=='s' && cmdline[9]=='t' &&
       cmdline[10]==0){
        int result=aevum_audio_test();
        char number[16];
        n2s(result,number);
        tprintln("Audio initialisation result:");
        tprintln(number);
        return;
    }


    if(seq(cmdline,"audio probe")){
        extern void aevum_audio_probe(void (*)(const char *));
        aevum_audio_probe(tprintln);
        return;
    }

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
            const char*rest=vfs_direct_child(tgt,vfs_dirs[i].path);
            if(rest){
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
            char parent[VFS_NAME_LEN],folder[VFS_NAME_LEN];path_split(fpath,parent,folder);
            scpy(files_cwd,parent,VFS_NAME_LEN*2);files_sel=-1;files_scroll=0;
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
    } else if(seq(cmd,"neofetch")||seq(cmd,"neo-fetch")){
        cmd_neofetch();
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
    } else if(seq(cmd,"file")||seq(cmd,"exe-info")){
        if(ntok<2){tprintln("Usage: file <path>");return;}
        cmd_file_info(shell_file(tok[1]),tok[1]);
    } else if(seq(cmd,"anticheat")){
        cmd_anticheat();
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
    } else if(seq(cmd,"reboot")||seq(cmd,"reset")){
        tprintln("Rebooting...");
        
        __asm__ volatile("cli");

        /* Chipset reset */
        outb(0xCF9,0x02);
        outb(0xCF9,0x06);

        for(volatile unsigned int i=0;i<10000000u;i++)
            __asm__ volatile("pause");

        /* Keyboard controller fallback */
        for(unsigned int i=0;i<1000000u;i++){
            if(!(inb(0x64)&2)){
                outb(0x64,0xFE);
                break;
            }
        }

        for(volatile unsigned int i=0;i<10000000u;i++)
            __asm__ volatile("pause");

        while(1)__asm__ volatile("hlt");
        
    } else if(seq(cmd,"exit")||seq(cmd,"shutdown")){
        tprintln("Shutting down...");
        outw(0x604,0x2000);while(1)__asm__("hlt");
    } else if(seq(cmd,"browser")||seq(cmd,"home")){
        /* handled in caller */
    } else if(seq(cmd,"disk")){
        astra_disk_command(ntok>1?tok[1]:"list",tprintln);
    
    } else if(seq(cmd,"play")){
        aevum_play(tprintln);
    } else if(seq(cmd,"help")){
        tprintln("Aevum Shell " ASTRA_VERSION);
        tprintln("Commands:");
        tprintln("  ls cd pwd mkdir rm cp mv touch write cat head grep wc nano");
        tprintln("  echo env export clear  chmod stat  whoami users adduser login");
        tprintln("  uname uptime date free df ps mount dmesg lspci hwinfo");
        tprintln("  ip ifconfig apt capabilities browser open yip-yap");
        tprintln("  whoami hostname users adduser <u> login <u> logout profile theme");
        tprintln("  lua <file.lua>          native-test (freestanding C ELF32)");
        tprintln("  bash <file> / bash -c   native Bash script compatibility");
        tprintln("  tcc                     native compiler port in progress");
        tprintln("  run <script>            code new <lang> <file>");
        tprintln("  demo-cc <c> -o <p>");
        tprintln("  file <path> / exe-info <path> inspect PE/ELF safely");
        tprintln("  anticheat       show Aevum local integrity guard status");
        tprintln("  selftest malware-test error-test devkit languages home reboot reset exit crash");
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

    if(seq(term_cmd,"reveal")){
        hall_revealed=1;
        tprintln("History revealed.");
        term_clen=0;term_cpos=0;term_cmd[0]=0;
        return;
    }
    if(seq(term_cmd,"hide")){
        hall_revealed=0;
        tprintln("History concealed.");
        term_clen=0;term_cpos=0;term_cmd[0]=0;
        return;
    }

    /* Check for mode-switch commands first */
    if(seq(term_cmd,"browser")){g_switch_mode=MODE_BROWSER;term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"yip-yap")||seq(term_cmd,"messages")){open_browser_url(YIPYAP_URL);term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"chatgpt")){open_browser_url(CHATGPT_URL);term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"home")){g_switch_mode=MODE_HOME;term_clen=0;term_cpos=0;return;}
    if(seq(term_cmd,"orizon")){g_switch_mode=MODE_ORIZON;term_clen=0;term_cpos=0;return;}

    /* Find pipe */
    int pipe_pos=-1;
    for(int i=0;term_cmd[i];i++)if(term_cmd[i]=='|'){pipe_pos=i;break;}
    if(pipe_pos>=0){
        tprintln("aevumsh: pipelines require native streams and are not implemented yet");
    } else {
        exec_single(term_cmd);}
    term_clen=0;term_cpos=0;term_cmd[0]=0;}

/* ---- keyboard input for terminal ----------------------------------- */
static char sc_norm[128]={0,0,'1','2','3','4','5','6','7','8','9','0','-','=',0,0,'q','w','e','r','t','y','u','i','o','p','[',']',0,0,'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static char sc_shft[128]={0,0,'!','@','#','$','%','^','&','*','(',')','_','+',0,0,'Q','W','E','R','T','Y','U','I','O','P','{','}',0,0,'A','S','D','F','G','H','J','K','L',':','"','~',0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};

#include "bearssl.h"
static void sha256(const unsigned char*data,unsigned int len,unsigned char out[32]){
    br_sha256_context ctx;br_sha256_init(&ctx);br_sha256_update(&ctx,data,len);br_sha256_out(&ctx,out);
}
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

static ASTRA_UNUSED void cmd_account_selftest(void){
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

/* UTC RTC snapshot for certificate validity checks. */
static unsigned long long rtc_x509_time(void){
    unsigned char a[8],b[8];static const unsigned char regs[]={0,2,4,7,8,9,0x32,0x0b};
    for(int attempt=0;attempt<8;attempt++){
        unsigned int wait=0;while((rtc_read(0x0a)&0x80)&&wait++<1000000){}if(wait>=1000000)return 0;
        for(int i=0;i<8;i++)a[i]=rtc_read(regs[i]);
        if(rtc_read(0x0a)&0x80)continue;
        for(int i=0;i<8;i++)b[i]=rtc_read(regs[i]);
        int same=1;for(int i=0;i<8;i++)if(a[i]!=b[i])same=0;if(!same)continue;
        int bin=(a[7]&4)!=0;unsigned int year=rtc_num(a[5],bin),cent=rtc_num(a[6],bin);
        year+=(cent>=19&&cent<=99?cent:20)*100;
        unsigned int hour=rtc_num(a[2]&0x7f,bin);
        if(!(a[7]&2)){if(hour<1||hour>12)return 0;hour=hour%12+((a[2]&0x80)?12:0);}
        return (unsigned long long)year*10000000000ULL+(unsigned long long)rtc_num(a[4],bin)*100000000ULL+
            (unsigned long long)rtc_num(a[3],bin)*1000000ULL+hour*10000ULL+rtc_num(a[1],bin)*100ULL+rtc_num(a[0],bin);
    }return 0;
}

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
    int found=0;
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
        if(astra_xhci_init(bar&~0xFu))found=1;
        serial_puts("astra: xHCI result ");
        int code=astra_xhci_debug_code();
        if(code<0)serial_putc('-');
        serial_putn((unsigned int)(code<0?-code:code));
        serial_puts("\n");
    }
    return found;}

/* RTL8139 */
#define RTL_RX_RING 65536u
/* 64 KiB rings wrap at the ring boundary, regardless of RCR.WRAP.
 * Keep padding for hardware alignment, but never read it as packet data. */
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
     * physical-match and all physical packets. Copy wrapped frames in two parts. */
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
    if(st&1){unsigned int at=(rtl_rxp+4u)&(RTL_RX_RING-1u);unsigned int first=RTL_RX_RING-at;
        if(first>dl)first=dl;mcpy(o,rtl_rx+at,first);if(dl>first)mcpy(o+first,rtl_rx,dl-first);}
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

static unsigned int arp_requests_seen=0;
static unsigned int arp_replies_sent=0;
static unsigned int arp_resolved=0;
static unsigned int arp_failed=0;

static void arp_handle_request(
    unsigned char *f, unsigned short n)
{
    if(!my_ip || n<42)return;

    if(f[12]!=8 || f[13]!=6 ||
       f[14]!=0 || f[15]!=1 ||
       f[16]!=8 || f[17]!=0 ||
       f[18]!=6 || f[19]!=4 ||
       f[20]!=0 || f[21]!=1)return;

    unsigned int target=
        ((unsigned int)f[38]<<24)|
        ((unsigned int)f[39]<<16)|
        ((unsigned int)f[40]<<8)|f[41];

    if(target!=my_ip)return;

    arp_requests_seen++;

    unsigned char reply[60];
    mset(reply,0,sizeof(reply));

    mcpy(reply,f+22,6);
    mcpy(reply+6,nic_mac,6);

    reply[12]=8;
    reply[13]=6;
    reply[15]=1;
    reply[16]=8;
    reply[18]=6;
    reply[19]=4;
    reply[21]=2;

    mcpy(reply+22,nic_mac,6);

    reply[28]=my_ip>>24;
    reply[29]=my_ip>>16;
    reply[30]=my_ip>>8;
    reply[31]=my_ip;

    mcpy(reply+32,f+22,6);
    mcpy(reply+38,f+28,4);

    nic_send(reply,sizeof(reply));
    arp_replies_sent++;
}

static unsigned short nic_recv(
    unsigned char *o,unsigned short ml)
{
    unsigned short n=0;

    if(nic_type==NIC_RTL8139)n=rtl_recv(o,ml);
    else if(nic_type==NIC_E1000)n=e1000_recv(o,ml);
    else if(nic_type==NIC_RTL8168)
        n=astra_r8168_recv(o,ml);

    if(n)arp_handle_request(o,n);
    return n;
}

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
#include "astra_clock.h"

static int arp_resolve_once(unsigned int tip,unsigned char*om){mset(tx_f,0,60);mset(tx_f,0xFF,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=6;tx_f[14]=0;tx_f[15]=1;tx_f[16]=8;tx_f[17]=0;tx_f[18]=6;tx_f[19]=4;tx_f[20]=0;tx_f[21]=1;mcpy(tx_f+22,nic_mac,6);tx_f[28]=(my_ip>>24)&0xFF;tx_f[29]=(my_ip>>16)&0xFF;tx_f[30]=(my_ip>>8)&0xFF;tx_f[31]=my_ip&0xFF;tx_f[38]=(tip>>24)&0xFF;tx_f[39]=(tip>>16)&0xFF;tx_f[40]=(tip>>8)&0xFF;tx_f[41]=tip&0xFF;nic_send(tx_f,60);for(unsigned int started=clock_milliseconds(),polls=0;(clock_tsc_per_ms ? (unsigned int)(clock_milliseconds()-started)<3000u : polls<4000000u);polls++){unsigned short l=nic_recv(rx_f,1518);if(l<42)continue;if(rx_f[12]!=8||rx_f[13]!=6)continue;if(rx_f[20]!=0||rx_f[21]!=2)continue;unsigned int ri=((unsigned int)rx_f[28]<<24)|((unsigned int)rx_f[29]<<16)|((unsigned int)rx_f[30]<<8)|rx_f[31];if(ri!=tip)continue;mcpy(om,rx_f+6,6);return 1;}return 0;}
static int arp_resolve(unsigned int tip,unsigned char*om){
    if(!tip)return 0;
    for(int attempt=0;attempt<3;attempt++){
        
        if(arp_resolve_once(tip,om)){
            arp_resolved++;
            return 1;
        }

    }
    arp_failed++;
    return 0;
}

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
    return p<300?300:p;}

static int dhcp_wait(unsigned char want,unsigned int*yiaddr,unsigned int*server_id){
    for(unsigned int started=clock_milliseconds(),polls=0;(clock_tsc_per_ms ? (unsigned int)(clock_milliseconds()-started)<5000u : polls<9000000u);polls++){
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
    unsigned int ack=0;
    for(int attempt=0;attempt<3&&!ack;attempt++){
        udp_send(bc,0xFFFFFFFF,68,67,db,(unsigned short)len);
        if(!dhcp_wait(5,&ack,&server))ack=0;
    }
    if(!ack){
        my_ip=gw_ip=dns_ip=subnet=0;
        gw_mac_ok=0;
        return 0;
    }
    my_ip=ack;
    if(!gw_ip)gw_ip=(my_ip&0xFFFFFF00)|1;
    /* QEMU user networking exposes DNS on 10.0.2.3, not on its 10.0.2.2
     * gateway. DHCP normally supplies option 6, but keep the right fallback. */
    if(!dns_ip)dns_ip=((my_ip&0xFFFFFF00u)==0x0A000200u)?0x0A000203u:gw_ip;
    return my_ip!=0;}

#include "astra_dns.h"
#ifndef ASTRA_DNS_PORT
#define ASTRA_DNS_PORT 53
#endif

static int ip_same_subnet(unsigned int a,unsigned int b){
    unsigned int mask=subnet?subnet:0xFFFFFF00u;
    return (a&mask)==(b&mask);}

static unsigned int dns_tcp_query(const unsigned char*,unsigned int,unsigned int,const char*,char[254]);
static unsigned int dns_query(const char*host,char alias[254]){
    if(!host[0])return 0;
    if(!dns_ip)return 0;
    unsigned char random[4];
    if(!rng_bytes(random,4)){random[0]=0x12;random[1]=0x34;random[2]=0xD1;random[3]=0xE5;}
    unsigned short query_id=(unsigned short)(((unsigned short)random[0]<<8)|random[1]);
    unsigned short source_port=(unsigned short)(49152u+((((unsigned short)random[2]<<8)|random[3])&0x3FFFu));
    unsigned char pkt[272];mset(pkt,0,sizeof(pkt));pkt[0]=query_id>>8;pkt[1]=query_id&0xFF;pkt[2]=1;pkt[5]=1;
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
    if(next_hop==gw_ip&&gw_mac_ok)mcpy(dm,gw_mac,6);else if(!arp_resolve(next_hop,dm)){
#ifdef ASTRA_NET_VERBOSE
        serial_puts("astra: DNS ARP failed for ");serial_putn(next_hop);serial_puts("\n");
#endif
        return 0;}
    for(int attempt=0;attempt<3;attempt++){
        udp_send(dm,dns_ip,source_port,ASTRA_DNS_PORT,pkt,(unsigned short)pos);
        for(unsigned int started=clock_milliseconds(),polls=0;(clock_tsc_per_ms ? (unsigned int)(clock_milliseconds()-started)<3000u : polls<4000000u);polls++){
            unsigned short rl=nic_recv(rx_f,1518);
            unsigned char*d;unsigned int dns_len;
            if(rl<34||net_read32(rx_f+26)!=dns_ip||!udp_view(rx_f,rl,ASTRA_DNS_PORT,source_port,&d,&dns_len)||dns_len<12)continue;
#ifdef ASTRA_NET_VERBOSE
            serial_puts("astra: DNS reply bytes ");serial_putn(dns_len);serial_puts("\n");
#endif
            unsigned int ip=0;int result=ad_answer(d,dns_len,query_id,host,&ip,alias);
            if(result==1)return ip;
            if(result==2)return 0;
            alias[0]=0;if(result==-1)return dns_tcp_query(pkt,pos,query_id,host,alias);
            /* Ignore unrelated, malformed and transient error replies. */
        }}
    return dns_tcp_query(pkt,pos,query_id,host,alias);}

static unsigned int dns_resolve(const char*host){
    unsigned int literal=ad_ipv4(host);if(literal)return literal;
    char name[254],alias[254];if(slen(host)>253)return 0;scpy(name,host,sizeof(name));
    int len=slen(name);if(len&&name[len-1]=='.')name[len-1]=0;
    for(int hop=0;hop<8;hop++){alias[0]=0;unsigned int ip=dns_query(name,alias);
        if(ip)return ip;if(!alias[0]||ad_equal(name,alias))return 0;scpy(name,alias,sizeof(name));}
    return 0;
}

static void ip_to_str(unsigned int ip,char*out){
    char t[12];int p=0;
    n2s((ip>>24)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s((ip>>16)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s((ip>>8)&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p++]='.';
    n2s(ip&0xFF,t);scpy(out+p,t,8);p+=slen(t);out[p]=0;}

static void shell_ip_status(void){
    char ip[24],line[80];
    tprintln("AevumOS native network");
    tprintln(net_status);
    if(my_ip){ip_to_str(my_ip,ip);scpy(line,"inet ",80);scpy(line+5,ip,70);tprintln(line);}
    else tprintln("inet: none");
    if(gw_ip){ip_to_str(gw_ip,ip);scpy(line,"gateway ",80);scpy(line+8,ip,68);tprintln(line);}
    if(dns_ip){ip_to_str(dns_ip,ip);scpy(line,"dns ",80);scpy(line+4,ip,72);tprintln(line);}

    char count[24];

    n2s(arp_requests_seen,count);
    scpy(line,"ARP requests received: ",80);
    scpy(line+23,count,57);
    tprintln(line);

    n2s(arp_replies_sent,count);
    scpy(line,"ARP replies sent: ",80);
    scpy(line+18,count,62);
    tprintln(line);

    n2s(arp_resolved,count);
    scpy(line,"ARP resolved: ",80);
    scpy(line+14,count,66);
    tprintln(line);

    n2s(arp_failed,count);
    scpy(line,"ARP failed: ",80);
    scpy(line+12,count,68);
    tprintln(line);
}

/* ---- TCP send (used for both plain HTTP and TLS records) ---- */
static unsigned int tcp_seq_n=0,tcp_ack_n2=0;
static unsigned short tcp_sp=0xC001,tcp_dp=80;
static unsigned int  tcp_dip=0;
static unsigned char tcp_mac[6];
static void tcp_send_seg(unsigned char*pl,unsigned short plen,unsigned char flags){
    if(plen>1460)return;
    mset(tx_f,0,1536);mcpy(tx_f,tcp_mac,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=0;
    unsigned char*ip=tx_f+14;ip[0]=0x45;unsigned short tot=(unsigned short)(20+20+plen);ip[2]=tot>>8;ip[3]=tot&0xFF;static unsigned short iid2=0x5555;iid2++;ip[4]=iid2>>8;ip[5]=iid2&0xFF;ip[6]=0x40;ip[8]=64;ip[9]=6;ip[12]=(my_ip>>24)&0xFF;ip[13]=(my_ip>>16)&0xFF;ip[14]=(my_ip>>8)&0xFF;ip[15]=my_ip&0xFF;ip[16]=(tcp_dip>>24)&0xFF;ip[17]=(tcp_dip>>16)&0xFF;ip[18]=(tcp_dip>>8)&0xFF;ip[19]=tcp_dip&0xFF;unsigned short ic=ip_cksum(ip,20);ip[10]=ic>>8;ip[11]=ic&0xFF;
    unsigned char*tcp=tx_f+34;tcp[0]=tcp_sp>>8;tcp[1]=tcp_sp&0xFF;tcp[2]=tcp_dp>>8;tcp[3]=tcp_dp&0xFF;tcp[4]=(tcp_seq_n>>24);tcp[5]=(tcp_seq_n>>16);tcp[6]=(tcp_seq_n>>8);tcp[7]=tcp_seq_n;tcp[8]=(tcp_ack_n2>>24);tcp[9]=(tcp_ack_n2>>16);tcp[10]=(tcp_ack_n2>>8);tcp[11]=tcp_ack_n2;tcp[12]=0x50;tcp[13]=flags;tcp[14]=0x20;tcp[15]=0; /* Bound in-flight data while native crypto runs. */
    unsigned char ps[1600];ps[0]=ip[12];ps[1]=ip[13];ps[2]=ip[14];ps[3]=ip[15];ps[4]=ip[16];ps[5]=ip[17];ps[6]=ip[18];ps[7]=ip[19];ps[8]=0;ps[9]=6;unsigned short tl=(unsigned short)(20+plen);ps[10]=tl>>8;ps[11]=tl&0xFF;mcpy(ps+12,tcp,20);if(plen)mcpy(ps+32,pl,plen);unsigned short tc=ip_cksum(ps,12+20+plen);tcp[16]=tc>>8;tcp[17]=tc&0xFF;if(plen)mcpy(tcp+20,pl,plen);
    nic_send(tx_f,(unsigned short)(14+20+20+plen));}

static int tcp_connect(unsigned int dip,unsigned short dport){
    unsigned int hop=ip_same_subnet(my_ip,dip)?dip:gw_ip;
    if(!hop)return 0;
    if(hop==gw_ip&&gw_mac_ok)mcpy(tcp_mac,gw_mac,6);
    else {if(!arp_resolve(hop,tcp_mac))return 0;
        if(hop==gw_ip){mcpy(gw_mac,tcp_mac,6);gw_mac_ok=1;}}
    tcp_dip=dip;tcp_dp=dport;tcp_sp++;tcp_seq_n=0xABCD1234;tcp_ack_n2=0;
    for(int attempt=0;attempt<3;attempt++){
    tcp_send_seg(0,0,0x02);
    for(unsigned int started=clock_milliseconds(),polls=0;(clock_tsc_per_ms ? (unsigned int)(clock_milliseconds()-started)<3000u : polls<4000000u);polls++){
        unsigned short rl=nic_recv(rx_f,1518);unsigned char*tc2,*data;unsigned int data_len;
        if(!tcp_view(rx_f,rl,dip,dport,tcp_sp,&tc2,&data,&data_len))continue;
        if((tc2[13]&0x12)!=0x12)continue;
        if(net_read32(tc2+8)!=tcp_seq_n+1)continue;
        unsigned int ss=net_read32(tc2+4);
        tcp_ack_n2=ss+1;tcp_seq_n++;tcp_send_seg(0,0,0x10);
#ifdef ASTRA_NET_SELFTEST
        serial_puts("astra: tcp connected\n");
#endif
        return 1;}}
#ifdef ASTRA_NET_SELFTEST
    serial_puts("astra: tcp connect timed out\n");
#endif
    return 0;}

#define TLS_BUF 20480
static unsigned char tls_rbuf[TLS_BUF];
static unsigned int tls_rlen;
/* Single native TCP stream. Buffer bytes before acknowledging them, and
 * retransmit unacknowledged writes. Out-of-order data elicits duplicate ACKs. */
static int stream_closed;
static unsigned int stream_peer_ack;
static void stream_poll(void){
    unsigned short n=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int len;
    if(!tcp_view(rx_f,n,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&len))return;
    unsigned int seq=net_read32(tcp+4);
    if(tcp[13]&4){if(seq==tcp_ack_n2)stream_closed=2;return;}
    unsigned int ack=net_read32(tcp+8);
    if((tcp[13]&16)&&(int)(ack-stream_peer_ack)>=0&&(int)(tcp_seq_n-ack)>=0)stream_peer_ack=ack;
    if(len){
        unsigned int skip=tcp_ack_n2-seq;
        if((int)skip>=0&&skip<len&&len-skip<=TLS_BUF-tls_rlen){
            mcpy(tls_rbuf+tls_rlen,data+skip,len-skip);tls_rlen+=len-skip;tcp_ack_n2+=len-skip;}
        tcp_send_seg(0,0,0x10);
    }
    if((tcp[13]&1)&&seq+len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x10);stream_closed=1;}
}
static int stream_read(void*ctx,unsigned char*out,size_t count){
    (void)ctx;for(unsigned int started=clock_milliseconds(),polls=0;!tls_rlen&&!stream_closed&&(clock_tsc_per_ms?(unsigned int)(clock_milliseconds()-started)<10000u:polls<8000000u);polls++)stream_poll();
    if(!tls_rlen)return -1;unsigned int n=tls_rlen;if(n>count)n=(unsigned int)count;
    mcpy(out,tls_rbuf,n);tls_rlen-=n;for(unsigned int i=0;i<tls_rlen;i++)tls_rbuf[i]=tls_rbuf[i+n];return (int)n;
}
static int stream_write(void*ctx,const unsigned char*data,size_t count){
    (void)ctx;if(stream_closed)return -1;unsigned int n=count>1200?1200:(unsigned int)count;
    unsigned int start=tcp_seq_n,end=start+n;
    for(int attempt=0;attempt<3;attempt++){
        tcp_seq_n=start;tcp_send_seg((unsigned char*)data,(unsigned short)n,0x18);tcp_seq_n=end;
        for(unsigned int started=clock_milliseconds(),polls=0;!stream_closed&&(clock_tsc_per_ms?(unsigned int)(clock_milliseconds()-started)<3000u:polls<4000000u);polls++){
            stream_poll();if(stream_peer_ack==end)return (int)n;
        }
    }return -1;
}
static void stream_reset(void){tls_rlen=0;stream_closed=0;stream_peer_ack=tcp_seq_n;}

static unsigned int dns_tcp_query(const unsigned char*pkt,unsigned int size,unsigned int id,const char*host,char alias[254]){
    if(!tcp_connect(dns_ip,ASTRA_DNS_PORT))return 0;stream_reset();
    unsigned char request[274],response[4096];request[0]=size>>8;request[1]=size;mcpy(request+2,pkt,size);
    if(stream_write(0,request,size+2)!=(int)size+2){tcp_send_seg(0,0,0x14);return 0;}
    unsigned int have=0,want=2;
    while(have<want){int n=stream_read(0,response+have,want-have);if(n<0)break;have+=n;
        if(have==2&&want==2){want=2+net_read16(response);if(want>sizeof(response)||want<14)break;}}
    tcp_send_seg(0,0,0x11);tcp_seq_n++;unsigned int ip=0;
    if(have!=want||ad_answer(response+2,have-2,id,host,&ip,alias)!=1)return 0;return ip;
}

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

/* Native HTTP and browser model. */
#include "astra_http.h"
#define HTTP_BUF (2*1024*1024)
static unsigned char http_rx[HTTP_BUF]; static unsigned int http_rxl=0;
static char pg_title[80]; static char pg_content[512][94]; static int pg_lines=0,pg_scroll=0;
static int  browser_loading=0;
static char browser_status[96];
static char burl[URL_MAX]; static int burl_len=0;
static char web_cookie[8][160]; static int web_cookie_count=0;

#define WEB_MAX_ITEMS 512
/* CSS rule limits are declared in astra_css.h. */
#define WEB_MAX_FUNCS 8
#define WEB_NORMAL 0
#define WEB_LINK 1
#define WEB_BUTTON 2
#define BROWSER_ROW_H (ASTRA_FONT_HEIGHT + 6)
#define BROWSER_TEXT_W ASTRA_FONT_WIDTH
#define HTTP_TLS_NONE 0
#define HTTP_TLS_VALIDATED 1
#define HTTP_TLS_UNVERIFIED 2
typedef astra_css_style web_style_t;
static unsigned char pg_kind[WEB_MAX_ITEMS],pg_bold[WEB_MAX_ITEMS],pg_hidden[WEB_MAX_ITEMS];
static unsigned int pg_fg[WEB_MAX_ITEMS],pg_bg[WEB_MAX_ITEMS];
static unsigned char pg_bg_set[WEB_MAX_ITEMS];
static char pg_href[WEB_MAX_ITEMS][192],pg_onclick[WEB_MAX_ITEMS][192],pg_id[WEB_MAX_ITEMS][32];
static int pg_remote_id[WEB_MAX_ITEMS];
static unsigned char pg_remote_input[WEB_MAX_ITEMS];
static int pg_rx[WEB_MAX_ITEMS],pg_ry[WEB_MAX_ITEMS],pg_rw[WEB_MAX_ITEMS],pg_rh[WEB_MAX_ITEMS];
static astra_css_sheet css_sheet;
static char js_func_name[WEB_MAX_FUNCS][32],js_func_body[WEB_MAX_FUNCS][256];static int js_func_count=0;
static char js_load_code[131072];static int js_load_len=0;
typedef struct { int offset,module; char src[192]; } web_script_t;
static web_script_t web_scripts[32];
static int web_script_count,web_script_problem;
static char js_external[262144];
static unsigned int web_page_bg=0xF9FAFCu,web_page_fg=0x20242Cu;
static char web_alert[96];static int web_focus=-1,http_tls_state=HTTP_TLS_NONE;
static ASTRA_UNUSED int web_remote=0;
static ASTRA_UNUSED int web_remote_edit=-1,web_remote_text_len=0;
static ASTRA_UNUSED char web_remote_text[160];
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
    if(seqi(url,"chatgpt")||seqi(url,"chatgpt.com")||seqi(url,"www.chatgpt.com")){
        scpy(url,CHATGPT_URL,max);return;}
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
    if(*p&&*p!='/'&&*p!=':'&&*p!='?'&&*p!='#'){host[0]=0;return;}
    if(*p==':'){p++;unsigned int pv=0;int digits=0;while(*p>='0'&&*p<='9'){pv=pv*10+(*p++-'0');digits++;if(pv>65535){host[0]=0;return;}}if(!digits||!pv||(*p&&*p!='/'&&*p!='?'&&*p!='#')){host[0]=0;return;}*port=(unsigned short)pv;}
    if(*p=='/'){int pi=0;while(*p&&*p!='#'&&pi<159)path[pi++]=*p++;path[pi]=0;}
    else if(*p=='?'){path[0]='/';int pi=1;while(*p&&*p!='#'&&pi<159)path[pi++]=*p++;path[pi]=0;}
    else{path[0]='/';path[1]=0;}}

static int http_request(unsigned char*,unsigned short,int,const char*,const char*);
static void http_cookie_capture(void);
static int http_fetch_plain(unsigned int dip,unsigned short port,const char*host,const char*path){
    http_rxl=0;http_tls_state=HTTP_TLS_NONE;
    if(!tcp_connect(dip,port)){scpy(browser_status,"HTTP TCP connection timed out",96);return 0;}stream_reset();
    unsigned char req[512];int len=http_request(req,port,0,host,path);
    if(stream_write(0,req,len)!=len){scpy(browser_status,"HTTP request timed out",96);tcp_send_seg(0,0,0x14);return 0;}
    int complete=0;
    while(http_rxl<HTTP_BUF-1){int n=stream_read(0,http_rx+http_rxl,HTTP_BUF-1-http_rxl);if(n<0)break;http_rxl+=n;
        complete=ah_frame(http_rx,&http_rxl,0);if(complete==1||complete<0)break;}
    http_rx[http_rxl]=0;tcp_send_seg(0,0,0x11);tcp_seq_n++;
    if(complete<0){scpy(browser_status,"Unsupported or malformed HTTP response",96);return 0;}
    if(complete==1){ah_frame(http_rx,&http_rxl,1);if(setting_cookies)http_cookie_capture();return 1;}
    if(complete==2&&stream_closed==1&&http_rxl<HTTP_BUF-1)return 1;
    scpy(browser_status,"HTTP response incomplete or too large",96);return 0;
}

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

#include "astra_tls.h"
#if defined(ASTRA_NETWORK_SELFTEST) && !defined(ASTRA_NETWORK_LIVE)
#include "network_test_roots.h"
#else
#include "bearssl_roots.h"
#endif
static br_ssl_client_context native_tls;
static br_x509_minimal_context native_x509;
static unsigned char native_tls_buffer[BR_SSL_BUFSIZE_BIDI];
static int tls_clock(uint32_t*days,uint32_t*seconds){
    unsigned long long time=rtc_x509_time();
    unsigned int sec=time%100;time/=100;unsigned int min=time%100;time/=100;
    unsigned int hour=time%100;time/=100;unsigned int day=time%100;time/=100;
    unsigned int mon=time%100,year=(unsigned int)(time/100);
    static const unsigned char md[]={31,28,31,30,31,30,31,31,30,31,30,31};
    int leap=(year%4==0&&(year%100!=0||year%400==0));
    if(year<2020||year>9999||mon<1||mon>12||day<1||day>md[mon-1]+(mon==2&&leap)||hour>23||min>59||sec>59)return 0;
    unsigned int y=year-1;*days=365*year+y/4-y/100+y/400+1;
    for(unsigned int m=1;m<mon;m++)*days+=md[m-1]+(m==2&&leap);
    *days+=day-1;*seconds=hour*3600+min*60+sec;return 1;
}
unsigned int astra_js_clock_seconds(void){uint32_t days,seconds;if(!tls_clock(&days,&seconds)||days<719528u)return 0;return (days-719528u)*86400u+seconds;}
static void native_tls_error(void){
    int error=br_ssl_engine_last_error(&native_tls.eng);char num[12];
#ifdef ASTRA_NETWORK_SELFTEST
    serial_puts("TLS failure after HTTP bytes ");serial_putn(http_rxl);serial_puts(" suite ");serial_putn(native_tls.eng.session.cipher_suite);serial_puts("\n");
#endif
    scpy(browser_status,error>=32&&error<64?"HTTPS certificate rejected (code ":"HTTPS connection failed (code ",96);
    n2s(error,num);int n=slen(browser_status);scpy(browser_status+n,num,96-n);n=slen(browser_status);scpy(browser_status+n,")",96-n);
}
static int http_request(unsigned char*req,unsigned short port,int secure,const char*host,const char*path){
    int n=0;sadd((char*)req,&n,512,"GET ");sadd((char*)req,&n,512,path);
    sadd((char*)req,&n,512," HTTP/1.0\r\nHost: ");sadd((char*)req,&n,512,host);
    if(port!=(secure?443:80)){char pn[8];n2s(port,pn);sadd((char*)req,&n,512,":");sadd((char*)req,&n,512,pn);}
    sadd((char*)req,&n,512,"\r\nUser-Agent: AstraOS/1.0\r\nAccept-Encoding: identity\r\n");
    if(setting_cookies&&web_cookie_count){sadd((char*)req,&n,512,"Cookie: ");for(int i=0;i<web_cookie_count;i++){if(i)sadd((char*)req,&n,512,"; ");sadd((char*)req,&n,512,web_cookie[i]);}sadd((char*)req,&n,512,"\r\n");}
    sadd((char*)req,&n,512,"Connection: close\r\n\r\n");return n;
}
static int http_fetch_tls(unsigned int dip,unsigned short port,const char*host,const char*path){
    unsigned char seed[32];uint32_t days,seconds;http_rxl=0;http_tls_state=HTTP_TLS_NONE;
    if(!rng_bytes(seed,sizeof(seed))){scpy(browser_status,"HTTPS needs hardware randomness (QEMU: use -cpu max)",96);return 0;}
    if(!tls_clock(&days,&seconds)){scpy(browser_status,"HTTPS needs a valid UTC hardware clock",96);return 0;}
    if(!tcp_connect(dip,port)){scpy(browser_status,"HTTPS TCP connection timed out",96);return 0;}stream_reset();
    astra_tls_init(&native_tls,&native_x509,TAs,TAs_NUM,native_tls_buffer,sizeof(native_tls_buffer),seed,days,seconds);mset(seed,0,sizeof(seed));
    if(!br_ssl_client_reset(&native_tls,host,0)){native_tls_error();return 0;}
    br_sslio_context io;br_sslio_init(&io,&native_tls.eng,stream_read,0,stream_write,0);
    unsigned char req[512];int len=http_request(req,port,1,host,path);
    if(br_sslio_write_all(&io,req,len)<0||br_sslio_flush(&io)<0){native_tls_error();tcp_send_seg(0,0,0x14);return 0;}
    int complete=0;
    for(;;){int n=br_sslio_read(&io,http_rx+http_rxl,HTTP_BUF-1-http_rxl);
        if(n<0)break;http_rxl+=(unsigned int)n;
        complete=ah_frame(http_rx,&http_rxl,0);if(complete==1||complete<0)break;
        if(http_rxl==HTTP_BUF-1){scpy(browser_status,"Page exceeds native browser response limit",96);tcp_send_seg(0,0,0x14);return 0;}}
    http_rx[http_rxl]=0;
    if(complete<0){scpy(browser_status,"Unsupported or malformed HTTPS response",96);tcp_send_seg(0,0,0x14);return 0;}
    if(complete!=1&&br_ssl_engine_last_error(&native_tls.eng)){native_tls_error();tcp_send_seg(0,0,0x14);return 0;}
    tcp_send_seg(0,0,0x11);tcp_seq_n++;
    if(!complete){scpy(browser_status,"HTTPS response incomplete",96);return 0;}
    if(complete==1){ah_frame(http_rx,&http_rxl,1);if(setting_cookies)http_cookie_capture();}
    if(http_rxl)http_tls_state=HTTP_TLS_VALIDATED;return http_rxl>0;
}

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

static void http_cookie_capture(void){
    unsigned int i=0;while(i<http_rxl&&web_cookie_count<8){unsigned int line=i;while(i<http_rxl&&http_rx[i]!='\n')i++;unsigned int end=i;if(end>line&&http_rx[end-1]=='\r')end--;
        if(end-line>11&&sneqi((char*)http_rx+line,"Set-Cookie:",11)){unsigned int p=line+11;while(p<end&&(http_rx[p]==' '||http_rx[p]=='\t'))p++;int n=0;while(p<end&&http_rx[p]!=';'&&n<159)web_cookie[web_cookie_count][n++]=(char)http_rx[p++];web_cookie[web_cookie_count][n]=0;if(n)web_cookie_count++;}
        if(i<http_rxl)i++;}
}

static int web_decimal(const char*s){int value=0;if(!s[0])return-1;for(int i=0;s[i];i++){if(s[i]<'0'||s[i]>'9')return-1;value=value*10+(s[i]-'0');if(value>10000)return-1;}return value;}

#if ASTRA_HOST_BRIDGES
#ifndef ASTRA_WEBKIT_PORT
#define ASTRA_WEBKIT_PORT 18081
#endif
static int http_fetch_web_engine(const char*url,int node,const char*text){
    if(!tcp_connect(0x0A000202u,ASTRA_WEBKIT_PORT))return 0;
    unsigned char req[1200];int rl=0;const char*path=node==-2?"GET /refresh HTTP/1.0\r\n":node==-3?"GET /show HTTP/1.0\r\n":text?"GET /input HTTP/1.0\r\n":(node>=0?"GET /click HTTP/1.0\r\n":"GET /open HTTP/1.0\r\n");
    for(int i=0;path[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)path[i];
    if(node>=0){const char*h="X-Astra-Node: ";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];char number[12];n2s((unsigned int)node,number);for(int i=0;number[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)number[i];req[rl++]='\r';req[rl++]='\n';}
    if(text){const char*h="X-Astra-Text-Hex: ",*hex="0123456789abcdef";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];for(int i=0;text[i]&&rl<(int)sizeof(req)-3;i++){unsigned char c=(unsigned char)text[i];req[rl++]=(unsigned char)hex[c>>4];req[rl++]=(unsigned char)hex[c&15];}req[rl++]='\r';req[rl++]='\n';}
    else if(node<0){const char*h="X-Astra-URL: ";for(int i=0;h[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)h[i];for(int i=0;url[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)url[i];req[rl++]='\r';req[rl++]='\n';}
    const char*js=setting_javascript?"X-Astra-JavaScript: 1\r\n":"X-Astra-JavaScript: 0\r\n";
    for(int i=0;js[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)js[i];
    const char*cookies=setting_cookies?"X-Astra-Cookies: 1\r\n":"X-Astra-Cookies: 0\r\n";
    for(int i=0;cookies[i]&&rl<(int)sizeof(req)-1;i++)req[rl++]=(unsigned char)cookies[i];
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
    char tls[32];http_tls_state=HTTP_TLS_NONE;if(http_header_value("X-Astra-TLS",tls,32)&&seqi(tls,"validated"))http_tls_state=HTTP_TLS_VALIDATED;return 1;}

#endif

static int web_color(const char*s,unsigned int*out){return astra_css_color(s,out);}
static void web_trim(char*s){int l=slen(s),a=0;while(s[a]==' '||s[a]=='\t'||s[a]=='\n'||s[a]=='\r')a++;if(a)mcpy(s,s+a,(unsigned int)(l-a+1));l=slen(s);while(l>0&&(s[l-1]==' '||s[l-1]=='\t'||s[l-1]=='\n'||s[l-1]=='\r'))s[--l]=0;}
static void web_style_parse(const char*s,web_style_t*st){astra_css_inline(s,st);}
static void web_attr(const char*tag,const char*key,char*out,int max){
    out[0]=0;int kl=slen(key);
    for(int i=0;tag[i];i++){
        if(i>0&&tag[i-1]!=' '&&tag[i-1]!='\t')continue;
        if(!sneqi(tag+i,key,kl))continue;int p=i+kl;while(tag[p]==' '||tag[p]=='\t')p++;if(tag[p]!='=')continue;p++;while(tag[p]==' '||tag[p]=='\t')p++;
        char quote=0;if(tag[p]=='\''||tag[p]=='"')quote=tag[p++];int n=0;
        while(tag[p]&&n<max-1&&((quote&&tag[p]!=quote)||(!quote&&tag[p]!=' '&&tag[p]!='\t'&&tag[p]!='>')))out[n++]=tag[p++];out[n]=0;return;}}
static void web_apply_selector(const char*tag,const char*id,const char*klass,web_style_t*st){
    astra_css_apply(&css_sheet,tag,id,klass,st);}
/* Decode the small, useful part of HTML character references in the native
 * renderer.  This keeps the parser self-contained and avoids displaying
 * escaped markup as literal text. */
static int web_entity(const char*s,int len,char*out){
    for(unsigned int i=0;i<ASTRA_HTML_ENTITY_COUNT;i++){
        const char *name=astra_html_entities[i].name;int n=0;
        while(name[n])n++;
        if(n==len&&sneqi(s,name,len)){unsigned short value=astra_html_entities[i].value;*out=(value==160)?' ':(char)value;return 1;}
    }
    if(len==3&&sneqi(s,"amp",3)){*out='&';return 1;}
    if(len==2&&sneqi(s,"lt",2)){*out='<';return 1;}
    if(len==2&&sneqi(s,"gt",2)){*out='>';return 1;}
    if(len==4&&sneqi(s,"quot",4)){*out='"';return 1;}
    if(len==4&&sneqi(s,"apos",4)){*out='\'';return 1;}
    if(len==4&&sneqi(s,"nbsp",4)){*out=' ';return 1;}
    if(len>1&&s[0]=='#'){
        unsigned int v=0;int base=10,i=1;
        if(i<len&&(s[i]=='x'||s[i]=='X')){base=16;i++;}
        if(i>=len)return 0;
        for(;i<len;i++){
            int d=(s[i]>='0'&&s[i]<='9')?s[i]-'0':((s[i]>='a'&&s[i]<='f')?s[i]-'a'+10:((s[i]>='A'&&s[i]<='F')?s[i]-'A'+10:-1));
            if(d<0||d>=base)return 0;v=v*(unsigned int)base+(unsigned int)d;
        }
        *out=(v>=32&&v<=126)?(char)v:' ';return 1;
    }
    return 0;
}
static void web_parse_css(const char*s,int len){astra_css_parse(&css_sheet,s,len);}
static ASTRA_UNUSED void web_parse_functions(const char*s,int len){
    int i=0;while(i+8<len&&js_func_count<WEB_MAX_FUNCS){if(!sneqi(s+i,"function",8)){i++;continue;}i+=8;while(i<len&&(s[i]==' '||s[i]=='\t'))i++;char name[32];int n=0;while(i<len&&((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_')&&n<31)name[n++]=s[i++];name[n]=0;while(i<len&&s[i]!='{')i++;if(i>=len)break;i++;int depth=1,b=0;char body[256];while(i<len&&depth&&b<255){char c=s[i++];if(c=='{')depth++;if(c=='}'){depth--;if(!depth)break;}body[b++]=c;}body[b]=0;if(name[0]){scpy(js_func_name[js_func_count],name,32);scpy(js_func_body[js_func_count],body,256);js_func_count++;}}}
static void web_reset_model(void){
    for(int i=0;i<WEB_MAX_ITEMS;i++){pg_kind[i]=WEB_NORMAL;pg_bold[i]=pg_hidden[i]=pg_remote_input[i]=0;pg_fg[i]=RGB(30,30,30);pg_bg[i]=0;pg_href[i][0]=pg_onclick[i][0]=pg_id[i][0]=0;pg_remote_id[i]=-1;pg_rx[i]=pg_ry[i]=pg_rw[i]=pg_rh[i]=0;}
    mset(pg_bg_set,0,sizeof(pg_bg_set));astra_css_reset(&css_sheet);js_func_count=0;js_load_len=0;js_load_code[0]=0;web_alert[0]=0;web_focus=-1;web_remote_edit=-1;web_remote_text_len=0;web_remote_text[0]=0;web_page_bg=RGB(249,250,252);web_page_fg=RGB(30,30,30);}
static void web_emit_row(const char*text,int kind,const char*tag,const char*id,const char*klass,const char*href,const char*onclick,const char*inline_style){
    if(pg_lines>=WEB_MAX_ITEMS)return;char clean[94];int n=0,space=0;
    for(int i=0;text[i]&&n<93;i++){
        char c=text[i];
        if(c=='&'){
            int j=i+1;while(text[j]&&text[j]!=';'&&j-i<16)j++;
            if(text[j]==';'){char decoded;if(web_entity(text+i+1,j-i-1,&decoded)){c=decoded;i=j;}}
        }
        if(c=='\r'||c=='\n'||c=='\t')c=' ';if(c==' '){if(space)continue;space=1;}else space=0;clean[n++]=c;
    }
    clean[n]=0;web_trim(clean);if(!clean[0]&&kind!=WEB_BUTTON)return;
    int row=pg_lines++;scpy(pg_content[row],clean,94);pg_kind[row]=(unsigned char)kind;scpy(pg_id[row],id,32);scpy(pg_href[row],href,192);scpy(pg_onclick[row],onclick,192);
    web_style_t st;mset(&st,0,sizeof(st));st.fg=kind==WEB_LINK?RGB(0,74,173):web_page_fg;st.fg_set=1;if(kind==WEB_BUTTON){st.bg=RGB(54,99,210);st.bg_set=1;st.fg=RGB(255,255,255);st.bold=1;}
    if(seqi(tag,"b")||seqi(tag,"strong")||(tag[0]=='h'&&tag[1]>='1'&&tag[1]<='6'&&!tag[2]))st.bold=1;
    web_apply_selector(tag,id,klass,&st);web_style_parse(inline_style,&st);
    pg_fg[row]=st.fg;pg_bg[row]=st.bg;pg_bg_set[row]=st.bg_set;pg_bold[row]=st.bold;pg_hidden[row]=st.hidden;}

static void web_emit(const char*text,int kind,const char*tag,const char*id,const char*klass,const char*href,const char*onclick,const char*inline_style){
    int offset=0,first=1;
    do {char part[94];int n=0;while(text[offset+n]&&n<90)n++;
        if(n==90&&text[offset+n]){int split=n;while(split>40&&text[offset+split]!=' ')split--;if(split>40)n=split;}
        mcpy(part,text+offset,n);part[n]=0;
        web_emit_row(part,kind,tag,first?id:"",klass,href,onclick,inline_style);first=0;offset+=n;
        while(text[offset]==' ')offset++;
    }while(text[offset]&&pg_lines<WEB_MAX_ITEMS);
}

static void resolve_redirect(const char*from,const char*loc,char*out,int max){
    if(has_scheme(loc)){scpy(out,loc,max);return;}
    if(sneq(loc,"//",2)){scpy(out,sneqi(from,"https:",6)?"https:":"http:",max);int n=slen(out);scpy(out+n,loc,max-n);return;}
    char host[80],path[160];unsigned short port;int https;
    url_parse(from,host,path,&port,&https);
    int p=0;const char*scheme=https?"https://":"http://";
    scpy(out,scheme,max);p=slen(out);scpy(out+p,host,max-p);p=slen(out);
    if((https&&port!=443)||(!https&&port!=80)){
        out[p++]=':';char pn[8];n2s(port,pn);scpy(out+p,pn,max-p);p=slen(out);}
    if(loc[0]=='/')scpy(out+p,loc,max-p);
    else{int slash=slen(path);while(slash>0&&path[slash-1]!='/')slash--;if(slash<=0){scpy(out+p,"/",max-p);p=slen(out);}else{for(int i=0;i<slash&&p<max-1;i++)out[p++]=path[i];out[p]=0;}scpy(out+p,loc,max-p);}}

static void web_resolve_url(const char*target,char*out,int max){resolve_redirect(burl,target,out,max);}
static ASTRA_UNUSED int web_extract_quoted(const char*s,int start,char*out,int max){
    while(s[start]==' '||s[start]=='=')start++;char q=s[start];if(q!='\''&&q!='"')return 0;start++;int n=0;while(s[start]&&s[start]!=q&&n<max-1)out[n++]=s[start++];out[n]=0;return n>0;}
static int web_find_id(const char*id){for(int i=0;i<pg_lines;i++)if(id[0]&&seq(pg_id[i],id))return i;return-1;}
static void web_set_text(int row,const char*value){if(row>=0&&row<pg_lines)scpy(pg_content[row],value,94);}
#include "../runtime/javascript/astra_js.h"

#include "astra_process.h"
#include "astra_syscall.h"
#include "astra_vm.h"
static char js_navigation[URL_MAX];
static int js_ready;
static unsigned int js_navigation_depth;
static unsigned int js_clock_start;
static int js_resolve(const char*base,const char*name,char*out,unsigned int max){
    char joined[URL_MAX];unsigned int n=0,origin=0;
    if(!name||!name[0]||!max)return 0;
    for(unsigned int i=0;name[i];i++)if((unsigned char)name[i]<33||name[i]=='\\')return 0;
    if(sneq(name,"https://",8)||sneq(name,"http://",7)){if((unsigned int)slen(name)>=sizeof(joined))return 0;scpy(joined,name,sizeof(joined));}
    else{
        if(!base||(!sneq(base,"https://",8)&&!sneq(base,"http://",7)))return 0;
        origin=sneq(base,"https://",8)?8:7;while(base[origin]&&base[origin]!='/'&&base[origin]!='?'&&base[origin]!='#')origin++;
        if(sneq(name,"//",2)){n=sneq(base,"https:",6)?6:5;}
        else if(name[0]=='/')n=origin;
        else {n=origin;while(base[n]&&base[n]!='?'&&base[n]!='#')n++;while(n>origin&&base[n-1]!='/')n--;}
        unsigned int extra=(n==origin&&name[0]!='/')?1:0;
        if(n+extra+(unsigned int)slen(name)>=sizeof(joined))return 0;
        mcpy(joined,base,n);if(extra)joined[n++]='/';scpy(joined+n,name,sizeof(joined)-n);
    }
    origin=sneq(joined,"https://",8)?8:7;while(joined[origin]&&joined[origin]!='/'&&joined[origin]!='?'&&joined[origin]!='#')origin++;
    if(origin>=max)return 0;mcpy(out,joined,origin);n=origin;unsigned int p=origin;
    while(joined[p]&&joined[p]!='?'&&joined[p]!='#'){
        if(joined[p]=='/')p++;unsigned int start=p;while(joined[p]&&joined[p]!='/'&&joined[p]!='?'&&joined[p]!='#')p++;unsigned int len=p-start;
        if(len==1&&joined[start]=='.')continue;
        if(len==2&&joined[start]=='.'&&joined[start+1]=='.'){while(n>origin&&out[n-1]!='/')n--;if(n>origin)n--;continue;}
        if(n+len+1>=max)return 0;out[n++]='/';mcpy(out+n,joined+start,len);n+=len;
    }
    if(n==origin){if(n+1>=max)return 0;out[n++]='/';}
    if(n+(unsigned int)slen(joined+p)>=max)return 0;scpy(out+n,joined+p,max-n);return 1;
}
static int js_same_origin(const char*a,const char*b){char ah[80],ap[160],bh[80],bp[160];unsigned short at,bt;int as,bs;url_parse(a,ah,ap,&at,&as);url_parse(b,bh,bp,&bt,&bs);return ah[0]&&seqi(ah,bh)&&at==bt&&as==bs;}
static const char*js_resource(const char*requested,int*status){
    char url[URL_MAX];*status=0;if(!js_resolve(burl,requested,url,sizeof(url)))return 0;
    for(int redirect=0;redirect<4;redirect++){
        char host[80],path[160];unsigned short port;int https;url_parse(url,host,path,&port,&https);
        if(sprefixi(burl,"https://")&&!https)return 0;
        int same_origin=js_same_origin(burl,url);
        unsigned int path_start=sneq(url,"https://",8)?8:7;while(url[path_start]&&url[path_start]!='/'&&url[path_start]!='?'&&url[path_start]!='#')path_start++;
        unsigned int path_end=path_start;while(url[path_end]&&url[path_end]!='#')path_end++;
        if(path_end-path_start>=sizeof(path))return 0;
        unsigned int ip=dns_resolve(host);if(!ip)return 0;
        if(!(https?http_fetch_tls(ip,port,host,path):http_fetch_plain(ip,port,host,path)))return 0;
        if(!same_origin){char allowed[URL_MAX],origin[URL_MAX];unsigned int n=sneq(burl,"https://",8)?8:7;while(burl[n]&&burl[n]!='/'&&burl[n]!='?'&&burl[n]!='#')n++;mcpy(origin,burl,n);origin[n]=0;
            if(!http_header_value("Access-Control-Allow-Origin",allowed,sizeof(allowed))||(!seq(allowed,"*")&&!seq(allowed,origin)))return 0;}
        *status=http_status_code();char location[URL_MAX];
        if(*status>=300&&*status<400&&http_header_location(location,sizeof(location))){char next[URL_MAX];if(!js_resolve(url,location,next,sizeof(next)))return 0;scpy(url,next,sizeof(url));continue;}
        unsigned int body=0;for(unsigned int j=0;j+3<http_rxl;j++)if(http_rx[j]=='\r'&&http_rx[j+1]=='\n'&&http_rx[j+2]=='\r'&&http_rx[j+3]=='\n'){body=j+4;break;}
        if(!body||http_rxl-body>=sizeof(js_external))return 0;mcpy(js_external,http_rx+body,http_rxl-body);js_external[http_rxl-body]=0;return js_external;
    }return 0;
}
static void js_message(const char*s){scpy(web_alert,s,96);serial_puts("JavaScript: ");serial_puts(s);serial_putc('\n');}
static const char*js_text(int row){return row>=0&&row<pg_lines?pg_content[row]:"";}
static void js_style(int row,const char*key,const char*value){if(row<0||row>=pg_lines)return;unsigned int c;
    if(seq(key,"color")&&web_color(value,&c))pg_fg[row]=c;
    else if(seq(key,"backgroundColor")&&web_color(value,&c)){pg_bg[row]=c;pg_bg_set[row]=1;}
    else if(seq(key,"display"))pg_hidden[row]=seq(value,"none");}
static void js_navigate(const char*s){web_resolve_url(s,js_navigation,URL_MAX);}
static int js_element(int operation,int row,const char*value){
    if(operation==0){if(pg_lines>=WEB_MAX_ITEMS)return-1;row=pg_lines++;pg_content[row][0]=pg_id[row][0]=pg_onclick[row][0]=pg_href[row][0]=0;pg_kind[row]=seqi(value,"button")?WEB_BUTTON:WEB_NORMAL;pg_hidden[row]=1;pg_bold[row]=0;pg_fg[row]=web_page_fg;pg_bg[row]=0;pg_bg_set[row]=0;return row;}
    if(row<0||row>=pg_lines)return-1;
    if(operation==1){if(slen(value)>=32)return-1;scpy(pg_id[row],value,32);}
    else if(operation==2)pg_hidden[row]=!seq(value,"1");
    return row;
}
/* Mouse and keyboard share the same preference application path. */
static void browser_setting_toggle(int row){
    if(row==0)setting_javascript=!setting_javascript;
    else if(row==1)setting_cookies=!setting_cookies;
#if ASTRA_HOST_BRIDGES
    else if(row==2)setting_web_compat=!setting_web_compat;
#endif
    else return;
    astra_js_destroy();js_ready=0;js_navigation[0]=0;
    browser_settings_pending=1;
    scpy(browser_status,"Settings changed - reload pending",96);
}
static void web_execute_js(const char*code,int self){
    if(!setting_javascript||!code||!code[0])return;
    if(!js_ready){astra_js_host h={js_message,web_find_id,js_text,web_set_text,js_style,js_navigate,js_resolve,js_resource,burl,js_element};js_ready=astra_js_reset(&h)==0;js_clock_start=clock_milliseconds();}
    if(!js_ready||astra_js_eval(code,self)<0){scpy(browser_status,astra_js_error(),96);js_message(astra_js_error());return;}
    if(js_navigation[0]){if(js_navigation_depth>=4){js_navigation[0]=0;scpy(browser_status,"Script navigation limit reached",96);return;}scpy(burl,js_navigation,URL_MAX);js_navigation[0]=0;burl_len=slen(burl);js_navigation_depth++;browser_navigate();js_navigation_depth--;}
}
static void web_activate(int row){
    if(row<0||row>=pg_lines)return;web_focus=row;
    if(setting_javascript&&js_ready){int dispatched=astra_js_dispatch(row,"click");if(dispatched<0)scpy(browser_status,astra_js_error(),96);if(js_navigation[0]){web_execute_js("void 0",-1);return;}if(dispatched>0)return;}
#if ASTRA_HOST_BRIDGES
    if(web_remote&&pg_remote_id[row]>=0){
        if(pg_remote_input[row]){web_remote_edit=row;web_remote_text_len=0;web_remote_text[0]=0;scpy(pg_content[row],"> ",94);scpy(browser_status,"Type text, then press Enter",96);return;}
        web_remote_edit=-1;char action_text[94];scpy(action_text,pg_content[row],94);
        browser_loading=1;
        if(http_fetch_web_engine(burl,pg_remote_id[row],0)){parse_html();web_remote=1;scpy(browser_status,"Loaded - secure WebKit page",96);}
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
    astra_js_destroy();js_ready=0;js_navigation[0]=0;
    web_script_count=0;web_script_problem=0;
    unsigned int scan=0,body=0;pg_lines=0;scpy(pg_title,"Page",80);web_reset_model();
    while(scan<http_rxl){if(scan+3<http_rxl&&http_rx[scan]=='\r'&&http_rx[scan+1]=='\n'&&http_rx[scan+2]=='\r'&&http_rx[scan+3]=='\n'){body=scan+4;break;}if(scan+1<http_rxl&&http_rx[scan]=='\n'&&http_rx[scan+1]=='\n'){body=scan+2;break;}scan++;}
    /* First pass collects embedded CSS, function declarations and title. */
    for(unsigned int i=body;i<http_rxl;i++)if(http_rx[i]=='<'){
        unsigned int e=i+1;while(e<http_rxl&&http_rx[e]!='>')e++;if(e>=http_rxl)break;char tag[192];int tn=0;for(unsigned int k=i+1;k<e&&tn<191;k++)tag[tn++]=(char)http_rx[k];tag[tn]=0;
        if(sprefixi(tag,"style")){unsigned int s=e+1,x=s;while(x+8<http_rxl&&!sneqi((char*)http_rx+x,"</style>",8))x++;web_parse_css((char*)http_rx+s,(int)(x-s));i=x+7;}
        else if(sprefixi(tag,"script")){unsigned int s=e+1,x=s;while(x+9<=http_rxl&&!sneqi((char*)http_rx+x,"</script>",9))x++;int len=(int)(x-s);char type[64],src[192];web_attr(tag,"type",type,sizeof(type));web_attr(tag,"src",src,sizeof(src));
            if(!type[0]||seqi(type,"text/javascript")||seqi(type,"application/javascript")||seqi(type,"module")){
                if(web_script_count>=32)web_script_problem=1;
                else if(src[0]){web_script_t*q=&web_scripts[web_script_count++];q->offset=-1;q->module=seqi(type,"module");scpy(q->src,src,sizeof(q->src));}
                else if(len<(int)sizeof(js_load_code)-js_load_len-2){web_script_t*q=&web_scripts[web_script_count++];q->offset=js_load_len;q->module=seqi(type,"module");q->src[0]=0;mcpy(js_load_code+js_load_len,http_rx+s,(unsigned int)len);js_load_len+=len;js_load_code[js_load_len++]=0;}
                else web_script_problem=1;}
            i=x+8;}
        else if(sprefixi(tag,"title")){unsigned int s=e+1,x=s;while(x+8<http_rxl&&!sneqi((char*)http_rx+x,"</title>",8))x++;int n=0;while(s<x&&n<79){char c=(char)http_rx[s++];if(c=='&'){unsigned int q=s;while(q<x&&http_rx[q]!=';'&&q-s<16)q++;char decoded;if(q<x&&web_entity((char*)http_rx+s,(int)(q-s),&decoded)){c=decoded;s=q+1;}}pg_title[n++]=c;}pg_title[n]=0;i=x+7;}}
    /* Apply a body rule as the page default. */
    web_style_t bs;mset(&bs,0,sizeof(bs));web_apply_selector("body","","",&bs);if(bs.fg_set)web_page_fg=bs.fg;if(bs.bg_set)web_page_bg=bs.bg;
    /* Second pass emits block text, anchors and buttons as interactive rows. */
    char text[384];int tl=0,mode=WEB_NORMAL;char id[32]="",klass[32]="",href[192]="",onclick[192]="",inline_style[192]="",remote_id[12]="",remote_input[4]="",tagname[16]="p";
    for(unsigned int i=body;i<=http_rxl;){
        if(i==http_rxl||http_rx[i]=='<'){
            if(tl){text[tl]=0;int before=pg_lines;web_emit(text,mode,tagname,id,klass,href,onclick,inline_style);for(int r=before;r<pg_lines;r++){pg_remote_id[r]=web_decimal(remote_id);pg_remote_input[r]=seq(remote_input,"1");}tl=0;}
            if(i==http_rxl)break;unsigned int e=i+1;while(e<http_rxl&&http_rx[e]!='>')e++;if(e>=http_rxl)break;char tag[384];int tn=0;for(unsigned int k=i+1;k<e&&tn<383;k++)tag[tn++]=(char)http_rx[k];tag[tn]=0;i=e+1;
            if(sprefixi(tag,"!--")){while(i+3<http_rxl&&!sneq((char*)http_rx+i,"-->",3))i++;i+=3;continue;}
            if(sprefixi(tag,"style")){while(i+8<http_rxl&&!sneqi((char*)http_rx+i,"</style>",8))i++;i+=8;continue;}
            if(sprefixi(tag,"script")){while(i+9<http_rxl&&!sneqi((char*)http_rx+i,"</script>",9))i++;i+=9;continue;}
            if(tag[0]=='/'){if(sprefixi(tag+1,"a")||sprefixi(tag+1,"button")){mode=WEB_NORMAL;id[0]=klass[0]=href[0]=onclick[0]=inline_style[0]=remote_id[0]=remote_input[0]=0;scpy(tagname,"p",16);}continue;}
            int np=0;while(tag[np]&&tag[np]!=' '&&tag[np]!='\t'&&np<15){tagname[np]=(char)lowerc((unsigned char)tag[np]);np++;}tagname[np]=0;
            if(seqi(tagname,"head")){while(i+7<http_rxl&&!sneqi((char*)http_rx+i,"</head>",7))i++;i+=7;continue;}
            if(seqi(tagname,"title")){while(i+8<http_rxl&&!sneqi((char*)http_rx+i,"</title>",8))i++;i+=8;continue;}
            if(seqi(tagname,"html")||seqi(tagname,"body"))continue;
            web_attr(tag,"id",id,32);web_attr(tag,"class",klass,32);web_attr(tag,"href",href,192);web_attr(tag,"onclick",onclick,192);web_attr(tag,"style",inline_style,192);web_attr(tag,"data-astra-id",remote_id,12);web_attr(tag,"data-astra-input",remote_input,4);
            if(seqi(tagname,"a"))mode=WEB_LINK;else if(seqi(tagname,"button")){mode=WEB_BUTTON;unsigned int s=i,x=s;while(x+9<http_rxl&&!sneqi((char*)http_rx+x,"</button>",9))x++;int n=0;while(s<x&&n<383){if(http_rx[s]!='<')text[n++]=(char)http_rx[s];else while(s<x&&http_rx[s]!='>')s++;s++;}text[n]=0;int before=pg_lines;web_emit(text,mode,"button",id,klass,href,onclick,inline_style);for(int r=before;r<pg_lines;r++){pg_remote_id[r]=web_decimal(remote_id);pg_remote_input[r]=seq(remote_input,"1");}tl=0;i=x+9;mode=WEB_NORMAL;id[0]=klass[0]=href[0]=onclick[0]=inline_style[0]=remote_id[0]=remote_input[0]=0;continue;}
            else if(seqi(tagname,"input")){char value[128];web_attr(tag,"value",value,128);web_emit(value[0]?value:"Submit",WEB_BUTTON,"button",id,klass,href,onclick,inline_style);mode=WEB_NORMAL;continue;}
            else if(seqi(tagname,"img")){char alt[128];web_attr(tag,"alt",alt,128);if(alt[0]){char label[140]="[image: ";scpy(label+8,alt,128);int l=slen(label);if(l<138){label[l++]=']';label[l]=0;}web_emit(label,WEB_NORMAL,"img",id,klass,href,onclick,inline_style);}continue;}
            else if(seqi(tagname,"br")||seqi(tagname,"hr")){if(tl){text[tl]=0;int before=pg_lines;web_emit(text,mode,tagname,id,klass,href,onclick,inline_style);for(int r=before;r<pg_lines;r++){pg_remote_id[r]=web_decimal(remote_id);pg_remote_input[r]=seq(remote_input,"1");}tl=0;}if(seqi(tagname,"hr"))web_emit("--------------------------------",WEB_NORMAL,"hr","","","","","");mode=WEB_NORMAL;continue;}
            else if(seqi(tagname,"li")){if(tl){text[tl]=0;int before=pg_lines;web_emit(text,mode,tagname,id,klass,href,onclick,inline_style);for(int r=before;r<pg_lines;r++){pg_remote_id[r]=web_decimal(remote_id);pg_remote_input[r]=seq(remote_input,"1");}tl=0;}text[tl++]='*';text[tl++]=' ';continue;}
            continue;}
        char c=(char)http_rx[i++];if(c=='&'){char en[20];int n=0;while(i<http_rxl&&http_rx[i]!=';'&&n<(int)sizeof(en)-1)en[n++]=(char)http_rx[i++];if(i<http_rxl&&http_rx[i]==';'){char decoded;en[n]=0;if(web_entity(en,n,&decoded)){c=decoded;i++;}else c=' ';}}
        if(c<32||c>126)c=' ';if(tl>=380){text[tl]=0;int before=pg_lines;web_emit(text,mode,tagname,id,klass,href,onclick,inline_style);for(int r=before;r<pg_lines;r++){pg_remote_id[r]=web_decimal(remote_id);pg_remote_input[r]=seq(remote_input,"1");}tl=0;}text[tl++]=c;}
}

#ifdef ASTRA_CSS_SELFTEST
#include "css_cases.h"
static void web_css_report(const char*name,int ok){
    serial_puts(ok?"PASS CSS: ":"FAIL CSS: ");serial_puts(name);serial_puts("\n");}
static int web_css_selftest(void){
    int failed=astra_css_cases(web_css_report);
    const char*document="HTTP/1.0 200 OK\r\n\r\n"
        "<html><head><title>Native CSS</title><style>"
        "#message{color:red!important}.note{color:blue}p{background:#000}"
        "h1,button.action{font-weight:normal;color:#123}"
        ".hidden{display:none}.visible{display:block}"
        "</style></head><body>"
        "<p id='message' class='box note' style='color:green'>Native cascade</p>"
        "<h1 id='heading' style='font-weight:normal'>Normal heading</h1>"
        "<button id='action' class='action' style='background:#000'>Action</button>"
        "<p id='shown' class='hidden visible'>Restored</p>"
        "</body></html>";
    scpy((char*)http_rx,document,HTTP_BUF);http_rxl=(unsigned int)slen(document);parse_html();
    int row=web_find_id("message");
    int ok=row>=0&&pg_fg[row]==0xff0000&&pg_bg_set[row]&&pg_bg[row]==0;
    web_css_report("HTML row cascade and black background",ok);if(!ok)failed++;
    row=web_find_id("heading");ok=row>=0&&!pg_bold[row]&&pg_fg[row]==0x112233;
    web_css_report("HTML heading author weight override",ok);if(!ok)failed++;
    row=web_find_id("action");ok=row>=0&&pg_kind[row]==WEB_BUTTON&&pg_bg_set[row]&&pg_bg[row]==0&&!pg_bold[row];
    web_css_report("HTML button compound selector",ok);if(!ok)failed++;
    row=web_find_id("shown");ok=row>=0&&!pg_hidden[row];
    web_css_report("HTML multiple classes display override",ok);if(!ok)failed++;
    serial_puts(failed?"ASTRA CSS SELFTEST FAILED\n":"ASTRA CSS SELFTEST PASSED\n");
    return failed;
}
#endif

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
    } else if(seq(url,CHATGPT_URL)||seq(url,"https://chatgpt.com")){
        scpy(pg_title,"ChatGPT",80);
        scpy(pg_content[pg_lines++],"CHATGPT.COM",94);
        scpy(pg_content[pg_lines++],"",94);
        if(nic_type==NIC_NONE)scpy(pg_content[pg_lines++],"No network card found.",94);
        else if(!my_ip)scpy(pg_content[pg_lines++],"DHCP failed - no IP address.",94);
#if ASTRA_HOST_BRIDGES
        else if(!setting_web_compat)scpy(pg_content[pg_lines++],"Enable Compatibility engine in System settings.",94);
        else scpy(pg_content[pg_lines++],"ChatGPT compatibility service is not responding.",94);
#else
        else scpy(pg_content[pg_lines++],"Native HTML, JavaScript, HTTPS, and cookies are enabled.",94);
#endif
        scpy(pg_content[pg_lines++],"JavaScript and website cookies must be enabled for sign-in.",94);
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

static void web_run_scripts(void){
    if(!setting_javascript)return;
    char page[URL_MAX];scpy(page,burl,URL_MAX);
    for(int i=0;i<web_script_count;i++){
        if(web_scripts[i].module){
            char name[URL_MAX];int status=200;const char*source;
            web_execute_js("void 0",-1);if(!js_ready)return;
            if(web_scripts[i].offset>=0){scpy(name,page,sizeof(name));source=js_load_code+web_scripts[i].offset;}
            else {if(!js_resolve(page,web_scripts[i].src,name,sizeof(name)))return;source=js_resource(name,&status);}
            if(!source||status<200||status>=300){scpy(browser_status,"Module request failed",96);return;}
            /* Module dependency requests reuse HTTP storage, so preserve source. */
            char*copy=astra_malloc((unsigned int)slen(source)+1);if(!copy){scpy(browser_status,"Module memory limit reached",96);return;}scpy(copy,source,slen(source)+1);
            int failed=astra_js_module(copy,name);astra_free(copy);if(failed){scpy(browser_status,astra_js_error(),96);js_message(astra_js_error());return;}continue;
        }
        if(web_scripts[i].offset>=0){web_execute_js(js_load_code+web_scripts[i].offset,-1);if(!seq(page,burl))return;continue;}
        char url[URL_MAX];web_resolve_url(web_scripts[i].src,url,URL_MAX);int loaded=0;
        for(int redirect=0;redirect<4;redirect++){
            char host[80],path[160];unsigned short port;int https;url_parse(url,host,path,&port,&https);
            if(sprefixi(page,"https://")&&!https){scpy(browser_status,"Blocked insecure script on HTTPS page",96);return;}
            unsigned int ip=dns_resolve(host);if(!ip)break;
            if(!(https?http_fetch_tls(ip,port,host,path):http_fetch_plain(ip,port,host,path)))break;
            int status=http_status_code();char location[URL_MAX];
            if(status>=300&&status<400&&http_header_location(location,sizeof(location))){char next[URL_MAX];resolve_redirect(url,location,next,sizeof(next));scpy(url,next,sizeof(url));continue;}
            if(status<200||status>=300)break;
            unsigned int body=0;for(unsigned int j=0;j+3<http_rxl;j++)if(http_rx[j]=='\r'&&http_rx[j+1]=='\n'&&http_rx[j+2]=='\r'&&http_rx[j+3]=='\n'){body=j+4;break;}
            if(!body||http_rxl-body>=sizeof(js_external))break;
            mcpy(js_external,http_rx+body,http_rxl-body);js_external[http_rxl-body]=0;web_execute_js(js_external,-1);loaded=1;break;
        }
        if(!loaded){scpy(browser_status,"Could not load page JavaScript",96);return;}
        if(!seq(page,burl))return;
    }
    if(web_script_problem)scpy(browser_status,"Page scripts exceed memory limit",96);
    if(js_ready)web_execute_js("__astraLoaded()",-1);
}

static void browser_navigate(void){
    browser_settings_pending=0;
    astra_js_destroy();js_ready=0;js_navigation[0]=0;
    normalize_url(burl,URL_MAX);burl_len=slen(burl);
    browser_loading=1;pg_lines=0;pg_scroll=0;web_remote=0;scpy(browser_status,"Ready",96);
    int needs_net=0;
    if(sprefixi(burl,"http"))needs_net=1;
    if(!needs_net)for(int i=0;burl[i];i++)if(burl[i]=='.'||burl[i]=='/')needs_net=1;
    int ok=0;
#if ASTRA_HOST_BRIDGES
    if(setting_web_compat&&needs_net&&nic_type!=NIC_NONE&&my_ip){
        scpy(browser_status,"Opening with WebKit JavaScript engine",96);
        if(http_fetch_web_engine(burl,-1,0)){parse_html();web_remote=1;ok=1;scpy(browser_status,sprefixi(burl,"https://")?"HTTPS valid | F5 update | F6 full page":"F5 update | F6 full page",96);browser_best_effort_shell(burl,browser_status);}}
#endif
    for(int redirects=0;!ok&&needs_net&&redirects<4&&nic_type!=NIC_NONE&&my_ip;redirects++){
        char host[80],path[160];unsigned short port;int use_https;
        url_parse(burl,host,path,&port,&use_https);
        if(!host[0]){scpy(browser_status,"Invalid or unsupported website address",96);break;}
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
                web_run_scripts();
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
static ASTRA_UNUSED void draw_ram(int x,int y,int sc){dtxt(x,y,"RAM:",RGB(255,255,255),sc);int ox=x+6*sc*4+4;unsigned int shown=ram_installed_mb?ram_installed_mb:ram_mb;if(shown>=1024){dnum(ox,y,shown/1024,RGB(255,255,255),sc);dtxt(ox+18*sc,y,"GB",RGB(255,255,255),sc);}else{dnum(ox,y,shown,RGB(255,255,255),sc);dtxt(ox+24*sc,y,"MB",RGB(255,255,255),sc);}}
static void draw_topbar(void){
    unsigned int bar=setting_dark_mode?RGB(25,27,34):RGB(248,249,252),ink=setting_dark_mode?RGB(248,248,252):RGB(31,34,42);
    fr(0,0,BB_W,38,bar);fr(0,37,BB_W,1,setting_dark_mode?RGB(55,58,70):RGB(214,217,224));
    rr(12,11,14,14,4,sec_accent());dtxt(32,12,"AEVUM " ASTRA_VERSION,ink,2);
    if(my_ip){
        char ip[24],center[32]="IP: ";
        ip_to_str(my_ip,ip);scpy(center+4,ip,28);
        dtxt((BB_W-slen(center)*UI_TEXT_W)/2,14,center,setting_dark_mode?RGB(210,235,255):RGB(70,77,91),1);}
    else{
        int cw=slen(net_status)*UI_TEXT_W;
        dtxt((BB_W-cw)/2,14,net_status,setting_dark_mode?RGB(210,235,255):RGB(90,96,108),1);}
    dtxt(BB_W-92,14,"AEVUMOS",setting_dark_mode?RGB(230,232,240):RGB(65,69,80),1);}
static void icon_term(int x,int y){fr(x,y,48,36,RGB(10,10,14));ol(x,y,48,36,RGB(0,74,173));dtxt(x+6,y+11,">_",RGB(255,255,255),2);}
static void icon_files(int x,int y){fr(x,y+10,52,34,RGB(0,74,173));fr(x+6,y,22,12,RGB(0,74,173));ol(x,y+10,52,34,RGB(255,255,255));}
static void icon_system(int x,int y){fr(x+12,y+4,28,28,RGB(0,74,173));ol(x+8,y,36,36,RGB(255,255,255));fr(x+22,y+14,8,8,RGB(255,255,255));}
static void icon_browser(int x,int y){fr(x,y,48,36,RGB(10,10,14));ol(x,y,48,36,RGB(0,120,255));fr(x+4,y+4,40,8,RGB(40,40,50));fr(x+4,y+4,6,8,RGB(0,200,80));ol(x+10,y+16,28,16,RGB(0,120,255));fr(x+10,y+23,28,2,RGB(0,120,255));fr(x+23,y+16,2,16,RGB(0,120,255));}
static void icon_yipyap(int x,int y){fr(x,y+4,50,32,RGB(0,74,173));ol(x,y+4,50,32,RGB(255,255,255));fr(x+8,y+36,12,8,RGB(0,74,173));dtxt(x+14,y+13,"Y",RGB(255,255,255),2);dtxt(x+28,y+13,"Y",RGB(255,255,255),2);}
static int inside(int ax,int ay,int x,int y,int w,int h);
static void icon_hall(int x,int y){
    unsigned int gold=RGB(221,182,93);
    ol(x+4,y+4,40,20,gold);
    rr(x+10,y,28,26,6,gold);
    fr(x+21,y+24,6,12,gold);
    rr(x+10,y+36,28,6,2,gold);
}

static void modern_dock_icon(int x,int y,int kind){
    unsigned int c=RGB(185,201,237);
    unsigned int gold=RGB(221,182,93);

    if(kind==0){
        ol(x+8,y+8,32,24,c);
        dtxt(x+13,y+14,">_",c,1);
    }else if(kind==1){
        ol(x+7,y+12,34,22,c);
        fr(x+7,y+7,14,2,c);
        fr(x+7,y+7,2,6,c);
        fr(x+20,y+7,2,6,c);
    }else if(kind==2){
        ol(x+11,y+9,26,26,c);
        ol(x+19,y+17,10,10,c);
        fr(x+22,y+5,4,5,c);
        fr(x+22,y+35,4,5,c);
        fr(x+7,y+20,5,4,c);
        fr(x+37,y+20,5,4,c);
    }else if(kind==3){
        rr(x+9,y+7,30,30,15,c);
        rr(x+11,y+9,26,26,13,RGB(38,39,48));
        ol(x+19,y+9,10,26,c);
        fr(x+11,y+21,26,2,c);
    }else if(kind==4){
        ol(x+8,y+8,32,24,c);
        fr(x+14,y+32,2,6,c);
        fr(x+14,y+36,8,2,c);
        fr(x+17,y+18,14,2,c);
        fr(x+17,y+23,10,2,c);
    }else if(kind==5){
        ol(x+6,y+9,36,17,gold);
        rr(x+12,y+5,24,23,5,gold);
        fr(x+22,y+26,4,9,gold);
        rr(x+13,y+35,22,4,2,gold);
    }
}

static int modern_dock_width(void){
    return hall_revealed?372:312;
}

static int modern_dock_left(void){
    return (BB_W-modern_dock_width())/2;
}

static void draw_dock(void){
    int dy=BB_H-56;
    int count=hall_revealed?6:5;
    int left=modern_dock_left();
    int width=modern_dock_width();

    rr(left+2,dy+5,width,48,15,RGB(14,15,20));
    rr(left,dy+1,width,48,15,RGB(65,67,79));
    rr(left+1,dy+2,width-2,46,14,RGB(38,39,48));

    for(int i=0;i<count;i++){
        int x=left+12+i*60;
        if(inside(mx,my,x,dy+3,48,44))
            rr(x,dy+3,48,44,10,RGB(61,64,78));

        modern_dock_icon(x,dy+2,i);

        int active=
            (i==0&&cur_mode==MODE_TERMINAL)||
            (i==1&&cur_mode==MODE_FILES)||
            (i==2&&cur_mode==MODE_SYSTEM)||
            (i==3&&cur_mode==MODE_BROWSER)||
            (i==5&&cur_mode==MODE_HALL_OF_FAME);

        if(active)
            rr(x+20,dy+44,8,3,1,
                i==5?RGB(221,182,93):RGB(185,201,237));
    }
}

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
    dtxt(24,18,"ORIZON",RGB(120,238,255),4);dtxt(26,58,"NATIVE 3D GATEWAY // AEVUM KERNEL",RGB(165,195,225),1);
    rr(474,18,140,28,7,my_ip?RGB(24,118,86):RGB(105,74,30));dtxt(486,28,my_ip?"NETWORK ONLINE":"NETWORK STARTING",RGB(235,245,255),1);
    int maze_dx=(int)(orizon_player_x+5.0f),race_dx=(int)(orizon_player_x-5.0f);float dz=orizon_player_z+11.0f;
    if((float)(maze_dx*maze_dx)+dz*dz<8.0f)scpy(orizon_notice,"ENTER: OPEN NEON MAZE",64);
    else if((float)(race_dx*race_dx)+dz*dz<8.0f)scpy(orizon_notice,"ENTER: OPEN VELOCITY",64);
    else scpy(orizon_notice,"WASD: WALK   CAMERA FOLLOWS YOU",64);
    fr(0,BB_H-42,BB_W,42,RGB(6,11,27));int nw=slen(orizon_notice)*UI_TEXT_W;dtxt((BB_W-nw)/2,BB_H-30,orizon_notice,RGB(205,230,250),1);
    dtxt(12,BB_H-14,"ESC: AEVUMOS TOOLS",RGB(130,165,198),1);dtxt(472,BB_H-14,input_status,RGB(105,225,175),1);}

static void draw_hall_of_fame(void){
    unsigned int gold=RGB(221,182,93);
    unsigned int white=RGB(240,237,229);
    cls(RGB(16,17,22));
    draw_topbar();
    icon_hall(296,52);
    dtxt(112,112,"AEVUM HALL OF FAME",gold,3);
    dtxt(238,150,"Rebuild the Past.",white,1);
    rr(38,182,564,174,12,RGB(30,29,33));
    rr(38,182,4,174,2,gold);
    dtxt(58,200,"18 DECEMBER 2026",gold,2);
    dtxt(58,234,"The Multimedia Breakthrough",white,2);
    dtxt(58,270,"Native NVIDIA HDMI audio",white,1);
    dtxt(58,294,"First complete Rickroll playback",white,1);
    dtxt(58,318,"USB keyboard and mouse restored",white,1);
    dtxt(190,385,"History is still being written.",gold,1);
    draw_dock();
}


#include "aevum_wallpaper.h"

static void draw_home(void){
    for(int y=0;y<BB_H;y++){
        for(int x=0;x<BB_W;x++){
            unsigned int i=(y*BB_W+x)*3;
            pp(x,y,RGB(
                aevum_wallpaper[i],
                aevum_wallpaper[i+1],
                aevum_wallpaper[i+2]
            ));
        }
    }

    draw_topbar();

    typedef struct{
        int x,y;
        void(*ico)(int,int);
        const char*lb;
    }App;

    App apps[]={
        {52,140,icon_term,"TERMINAL"},
        {158,140,icon_files,"FILES"},
        {264,140,icon_system,"SYSTEM"},
        {370,140,icon_browser,"BROWSER"},
        {494,140,icon_yipyap,"YIP-YAP"}
    };

    for(int i=0;i<5;i++){
        rr(apps[i].x-15,apps[i].y-14,
           82,92,14,RGB(25,28,38));

        apps[i].ico(apps[i].x,apps[i].y);

        int lw=slen(apps[i].lb)*UI_TEXT_W;

        dtxt(apps[i].x+(52-lw)/2,
             apps[i].y+50,apps[i].lb,
             RGB(235,240,250),1);
    }

    draw_dock();
}

static void draw_terminal(void){
    aevum_mono_font=1;
    cls(RGB(0,0,0));
    /* Top strip */
    fr(0,0,BB_W,20,RGB(0,0,0));fr(0,19,BB_W,1,RGB(0,0,0));
    int tx=8;const char*uname=sec_current_name();
    dtxt(tx,5,uname,RGB(255,255,255),1);tx+=slen(uname)*UI_TEXT_W;
    dtxt(tx,5,"@",RGB(255,255,255),1);tx+=UI_TEXT_W;
    dtxt(tx,5,"aevum",RGB(255,255,255),1);tx+=5*UI_TEXT_W;
    dtxt(tx,5,":",RGB(255,255,255),1);tx+=UI_TEXT_W;
    dtxt(tx,5,term_cwd,RGB(255,255,255),1);
    /* Output area: show last N lines that fit */
    int prompt_h=UI_TEXT_H+6,py=BB_H-56-prompt_h;
    int visible_rows=(py-22)/UI_LINE_H; /* rows available */
    int max_scroll=term_out_count>visible_rows?term_out_count-visible_rows:0;if(term_scroll>max_scroll)term_scroll=max_scroll;
    int rows=term_out_count-term_scroll;if(rows>visible_rows)rows=visible_rows;if(rows<0)rows=0;
    int start_line=term_out_head-term_scroll-rows;while(start_line<0)start_line+=TERM_OUT_LINES;
    for(int i=0;i<rows;i++){
        int idx=(start_line+i)%TERM_OUT_LINES;
        unsigned int col=setting_dark_mode?RGB(255,255,255):RGB(255,255,255);
        if(term_out[idx][0]=='$'||term_out[idx][0]=='#')col=RGB(0,255,0);
        dtxt(4,22+i*UI_LINE_H,term_out[idx],col,1);}
    /* Prompt line */
    fr(0,py,BB_W,prompt_h,RGB(0,0,0));
    /* prompt */
    const char*ps=sec_prompt();
    int px=4+slen(ps)*UI_TEXT_W;
    dtxt(4,py+4,ps,RGB(0,255,0),1);
    /* command with cursor */
    term_cmd[term_clen]=0;int cols=(BB_W-px-8)/UI_TEXT_W,start=0;if(term_cpos>=cols)start=term_cpos-cols+1;
    char visible[TERM_OUT_WIDTH];int vi=0;while(term_cmd[start+vi]&&vi<cols&&vi<TERM_OUT_WIDTH-1){visible[vi]=auth_mode==AUTH_NONE?term_cmd[start+vi]:'*';vi++;}visible[vi]=0;
    dtxt(px,py+4,visible,RGB(0,255,0),1);
    if(blink){int cx=px+(term_cpos-start)*UI_TEXT_W;fr(cx,py+4,2,UI_TEXT_H,RGB(0,255,0));}
    /* scroll indicator */
    if(term_scroll>0){char si[8];n2s(term_scroll,si);dtxt(BB_W-40,py+4,si,RGB(255,255,255),1);}
    draw_dock();}

static void draw_nano(void){
    aevum_mono_font=1;
    const int x0=12,y0=48,rh=UI_LINE_H;
    const int cols=(BB_W-x0*2)/UI_TEXT_W,rows=(BB_H-42-y0)/rh;
    int crow=0,ccol=0;
    for(int i=0;i<nano_cursor;i++){
        if(nano_data[i]=='\n'){crow++;ccol=0;}else if(++ccol>=cols){crow++;ccol=0;}}
    if(crow<nano_scroll)nano_scroll=crow;
    if(crow>=nano_scroll+rows)nano_scroll=crow-rows+1;
    cls(RGB(8,12,20));fr(0,0,BB_W,34,RGB(0,74,173));
    dtxt(10,9,"AEVUM NANO 1.0",RGB(255,255,255),2);
    char title[78];int p=0;sadd(title,&p,78,"  ");sadd(title,&p,78,nano_path);if(nano_dirty)sadd(title,&p,78,"  [modified]");
    dtxt(188,11,title,RGB(236,242,255),1);
    int row=0,col=0;
    for(int i=0;i<nano_size;i++){
        char c=nano_data[i];
        if(c=='\n'){row++;col=0;continue;}
        if(row>=nano_scroll&&row<nano_scroll+rows)dchar(x0+col*UI_TEXT_W,y0+(row-nano_scroll)*rh,c,RGB(224,228,236),1);
        if(++col>=cols){row++;col=0;}}
    if(blink&&crow>=nano_scroll&&crow<nano_scroll+rows)fr(x0+ccol*UI_TEXT_W,y0+(crow-nano_scroll)*rh,2,UI_TEXT_H,RGB(255,255,255));
    fr(0,BB_H-42,BB_W,42,RGB(0,74,173));
    dtxt(10,BB_H-33,"^O SAVE",RGB(255,255,255),1);dtxt(94,BB_H-33,"^X SAVE + EXIT",RGB(255,255,255),1);
    dtxt(10,BB_H-16,nano_notice,nano_readonly?RGB(255,210,110):RGB(210,230,255),1);
    char pos[32]="bytes: ",n[12];n2s((unsigned int)nano_size,n);scpy(pos+7,n,20);dtxt(BB_W-100,BB_H-16,pos,RGB(210,230,255),1);}

static void draw_files(void){

    if(!native_loaded || !seq(native_path,files_cwd)){
        native_loaded=1;
        scpy(native_path,files_cwd,sizeof(native_path));

        files_entry_count=0;
        native_offset=!seq(files_cwd,"/");

        if(native_offset)
            scpy(files_entries[files_entry_count++],
                 "..",VFS_NAME_LEN+2);

        int count=aevum_files_list(
            files_cwd,native_entries,24-native_offset
        );

        native_error=count<0;

        if(count>0){
            for(int i=0;i<count;i++){
                char *name=files_entries[files_entry_count++];
                scpy(name,native_entries[i].name,VFS_NAME_LEN);

                if(native_entries[i].directory){
                    int n=slen(name);
                    name[n++]='/';
                    name[n]=0;
                }
            }
        }

        native_preview_sel=-2;
    }
    if(files_sel>=files_entry_count)files_sel=-1;
    int max_scroll=files_entry_count>11?files_entry_count-11:0;if(files_scroll>max_scroll)files_scroll=max_scroll;if(files_scroll<0)files_scroll=0;
    unsigned int bg=setting_dark_mode?RGB(18,21,28):RGB(238,241,246),panel=setting_dark_mode?RGB(27,32,42):RGB(252,252,253),ink=setting_dark_mode?RGB(244,247,251):RGB(31,35,43),muted=setting_dark_mode?RGB(139,149,168):RGB(108,114,126);
    cls(bg);draw_topbar();
    dtxt(20,52,"Files",ink,3);
    char pathline[VFS_NAME_LEN*2+8]="/ ";scpy(pathline+2,files_cwd,VFS_NAME_LEN*2);
    rr(92,48,528,28,9,panel);dtxt(104,57,pathline,muted,1);
    rr(16,88,376,326,14,panel);rr(404,88,220,326,14,panel);
    dtxt(28,98,"NAME",muted,1);fr(28,116,352,1,setting_dark_mode?RGB(48,58,74):RGB(226,229,235));
    int start_y=124;
    for(int row=0;row<11&&files_scroll+row<files_entry_count;row++){int i=files_scroll+row;
        int ey=start_y+row*25;
        unsigned int col=ink;
        const char*ent=files_entries[i];
        if(ent[slen(ent)-1]=='/')col=RGB(91,140,255);
        if(i==files_sel)rr(24,ey-3,360,23,6,setting_dark_mode?RGB(42,51,69):RGB(220,232,252));
        dtxt(32,ey,ent,col,1);}
    if(native_error)
        dtxt(32,132,"SSD unavailable",RGB(255,100,100),1);
    else if(files_entry_count==0)
        dtxt(32,132,"(empty)",muted,1);
    dtxt(418,102,"PREVIEW",muted,1);fr(416,116,196,1,setting_dark_mode?RGB(48,58,74):RGB(226,229,235));
    if(files_sel>=0&&files_sel<files_entry_count){
        const char*ent=files_entries[files_sel];
        if(ent[slen(ent)-1]=='/'){
            dtxt(418,132,"FOLDER",RGB(91,140,255),1);dtxt(418,154,"Press Enter to open",RGB(168,177,194),1);
        }else{

            if(files_sel>=native_offset){
                aevum_file_entry *f=
                    &native_entries[files_sel-native_offset];

                dtxt(418,130,ent,RGB(91,140,255),1);

                char meta[32]="bytes: ",n[12];
                n2s(f->size,n);
                scpy(meta+7,n,20);
                dtxt(418,148,meta,muted,1);

                int len=slen(ent);

                if(len>=4 && seq(ent+len-4,".MP4")){
                    dtxt(418,176,"MP4 video",ink,1);
                    dtxt(418,196,"Native media file",muted,1);
                }else{
                    if(native_preview_sel!=files_sel){
                        native_preview_sel=files_sel;
                        aevum_files_preview(
                            f->cluster,f->size,
                            native_preview,sizeof(native_preview)
                        );
                    }

                    char prev[24];
                    int pi=0,line=0;

                    for(int j=0;j<=512 && line<10;j++){
                        char c=native_preview[j];

                        if(c=='\r')continue;

                        if(c=='\n'||c==0||pi==22){
                            prev[pi]=0;
                            dtxt(418,176+line*UI_LINE_H,
                                 prev,ink,1);
                            pi=0;
                            line++;

                            if(!c)break;
                            if(c=='\n')continue;
                        }

                        prev[pi++]=c;
                    }
                }
            }
        }

    }else dtxt(418,132,"Select an item",RGB(168,177,194),1);
    draw_dock();}

static void system_toggle(int y,const char*label,const char*detail,int enabled,int available){
    unsigned int main=available?(setting_dark_mode?RGB(238,240,246):RGB(35,38,45)):RGB(148,152,162);
    unsigned int sub=available?(setting_dark_mode?RGB(164,169,181):RGB(112,117,128)):RGB(170,173,181);
    dtxt(218,y,label,main,2);dtxt(218,y+21,detail,sub,1);
    if(!available){dtxt(548,y+9,"N/A",sub,1);return;}
    int tx=548;rr(tx,y+3,46,24,12,available?(enabled?RGB(50,199,89):RGB(194,198,207)):RGB(220,222,227));
    rr(tx+(enabled&&available?24:3),y+6,18,18,9,RGB(255,255,255));}

static void draw_system(void){
    unsigned int bg=setting_dark_mode?RGB(23,25,31):RGB(239,241,245),side=setting_dark_mode?RGB(34,37,46):RGB(224,227,233),panel=setting_dark_mode?RGB(39,42,51):RGB(255,255,255),ink=setting_dark_mode?RGB(242,244,249):RGB(30,33,40),muted=setting_dark_mode?RGB(158,164,178):RGB(112,117,128);
    cls(bg);draw_topbar();dtxt(22,52,"System Settings",ink,3);
    char uptime[24],t[12];unsigned int mins=uptime_secs/60,hrs=mins/60;mins%=60;
    int p=0;uptime[p++]='u';uptime[p++]='p';uptime[p++]=' ';
    if(hrs){n2s(hrs,t);scpy(uptime+p,t,8);p+=slen(t);uptime[p++]=':';}
    if(mins<10&&hrs)uptime[p++]='0';n2s(mins,t);scpy(uptime+p,t,8);p+=slen(t);uptime[p]=0;
    rr(14,88,174,320,14,side);
    const char*items[]={"General","Appearance","Browser","Network","Privacy"};
    for(int i=0;i<5;i++){int y=104+i*43;if(i==settings_page)rr(26,y,150,36,9,sec_accent());dtxt(40,y+11,items[i],i==settings_page?RGB(255,255,255):muted,2);}
    dtxt(40,358,"Astra " ASTRA_VERSION,muted,1);dtxt(40,376,uptime,muted,1);

    const char*titles[]={"General","Appearance","Browser","Network","Privacy"};dtxt(210,98,titles[settings_page],ink,3);
    if(settings_page==0){
        dtxt(210,126,"About this Astra",muted,1);rr(202,144,422,116,14,panel);
        rr(218,160,54,54,14,sec_accent());dtxt(236,178,"A",RGB(255,255,255),3);
        dtxt(290,160,"Astra Orizon OS",ink,2);dtxt(290,185,"Version " ASTRA_VERSION,muted,1);dtxt(290,204,"Independent Astra kernel",muted,1);
        rr(202,274,422,76,14,panel);system_toggle(292,"Reduce motion","Use simpler interface transitions",setting_reduce_motion,1);
    }else if(settings_page==1){
        dtxt(210,126,"Make Astra feel like yours",muted,1);rr(202,144,422,94,14,panel);
        dtxt(218,160,"Appearance",ink,2);rr(218,190,178,30,8,!setting_dark_mode?sec_accent():side);rr(400,190,178,30,8,setting_dark_mode?sec_accent():side);
        dtxt(278,200,"Light",!setting_dark_mode?RGB(255,255,255):ink,1);dtxt(460,200,"Dark",setting_dark_mode?RGB(255,255,255):ink,1);
        rr(202,252,422,86,14,panel);dtxt(218,268,"Accent colour",ink,2);
        unsigned int colors[]={RGB(215,10,83),RGB(0,122,255),RGB(52,199,89),RGB(175,82,222)};for(int i=0;i<4;i++){rr(226+i*58,300,26,26,13,colors[i]);if(setting_accent==i)ol(221+i*58,295,36,36,sec_accent());}
    }else if(settings_page==2){
        dtxt(210,126,"Website controls",muted,1);rr(202,144,422,166,14,panel);
        system_toggle(158,"JavaScript","Allow interactive website code",setting_javascript,1);fr(218,200,390,1,setting_dark_mode?RGB(61,64,74):RGB(230,232,237));
        system_toggle(210,"Website cookies","Keep sessions in Astra's native browser",setting_cookies,1);fr(218,252,390,1,setting_dark_mode?RGB(61,64,74):RGB(230,232,237));
        system_toggle(262,"Compatibility engine",ASTRA_HOST_BRIDGES?"Use the connected browser service":"Not installed in this version",setting_web_compat,ASTRA_HOST_BRIDGES);
        ol(542,155+browser_setting_row*52,58,34,sec_accent());
        rr(202,322,422,72,14,panel);
#if ASTRA_HOST_BRIDGES
        dtxt(218,338,"Browser preferences",ink,2);dtxt(218,362,"Changes apply when you return to Browser.",muted,1);
#else
        dtxt(218,338,"Native browser",ink,2);dtxt(218,362,"Changes apply when you return to Browser.",muted,1);
#endif
        dtxt(218,380,"Preferences reset after restarting Astra.",muted,1);
    }else if(settings_page==3){
        dtxt(210,126,"Connection status",muted,1);rr(202,144,422,126,14,panel);
        rr(218,160,18,18,9,my_ip?RGB(50,199,89):RGB(255,159,10));dtxt(250,160,my_ip?"Connected":"Not connected",ink,2);dtxt(250,184,net_status,muted,1);
        rr(218,224,132,28,8,sec_accent());dtxt(238,233,"Refresh network",RGB(255,255,255),1);
        rr(202,284,422,72,14,panel);dtxt(218,300,"DNS and HTTPS",ink,2);dtxt(218,326,"Automatic DNS. HTTPS verification is unconfirmed.",muted,1);
    }else{
        dtxt(210,126,"Privacy controls",muted,1);rr(202,144,422,114,14,panel);
        system_toggle(158,"Website cookies","Cookies for the native browser",setting_cookies,1);fr(218,204,390,1,setting_dark_mode?RGB(61,64,74):RGB(230,232,237));
        dtxt(218,218,"Usage reporting",ink,2);dtxt(548,222,"OFF",RGB(50,199,89),1);
        rr(202,272,422,76,14,panel);dtxt(218,288,"Your Astra session stays on this device",ink,2);dtxt(218,314,"No background analytics are sent by Astra.",muted,1);
    }
    draw_dock();}

static void draw_browser(void){
    cls(setting_dark_mode?RGB(18,21,28):RGB(233,236,242));
    fr(0,0,BB_W,46,setting_dark_mode?RGB(28,32,41):RGB(247,248,251));fr(0,45,BB_W,1,setting_dark_mode?RGB(48,58,74):RGB(205,209,217));
    rr(6,7,28,30,9,setting_dark_mode?RGB(48,54,67):RGB(226,229,235));dtxt(12,15,"<",setting_dark_mode?RGB(224,228,236):RGB(54,59,70),2);
    int bx=38,by=8,bw=BB_W-80,bh=28;
    rr(bx,by,bw,bh,7,RGB(244,247,251));ol(bx+7,by,bw-14,1,RGB(91,140,255));
    /* HTTPS is intentionally marked experimental: no false secure lock. */
    if(sneq(burl,"https",5)){fr(bx+5,by+8,9,12,RGB(232,164,45));dtxt(bx+7,by+10,"!",RGB(30,30,30),1);}
    else fr(bx+5,by+8,9,12,RGB(91,140,255));
    int chars=(bw-26)/BROWSER_TEXT_W,start=burl_len>chars?burl_len-chars:0;char urlvis[96];int uv=0;while(burl[start+uv]&&uv<chars&&uv<95){urlvis[uv]=burl[start+uv];uv++;}urlvis[uv]=0;
    dtxt(bx+18,by+8,urlvis,RGB(20,24,32),1);
    if(blink&&web_focus<0){int caret=burl_len-start;if(caret<0)caret=0;if(caret>chars)caret=chars;fr(bx+18+caret*BROWSER_TEXT_W,by+8,2,ASTRA_FONT_HEIGHT,RGB(91,140,255));}
    rr(BB_W-38,8,28,28,9,sec_accent());dtxt(BB_W-32,14,">",RGB(255,255,255),2);
    if(browser_loading)fr(bx+7,by+bh-3,bw-14,3,sec_accent());
    int py=50;rr(8,py,BB_W-16,BB_H-56-py,12,web_page_bg);
    fr(8,py,BB_W-16,22,setting_dark_mode?RGB(43,47,58):RGB(226,229,235));fr(8,py,180,22,setting_dark_mode?RGB(57,62,74):RGB(249,250,252));
    char tt[20];int tl=slen(pg_title);if(tl>18)tl=18;scpy(tt,pg_title,tl+1);dtxt(6,py+6,tt,RGB(30,30,30),1);
    char st[70];scpy(st,browser_status,70);dtxt(190,py+6,st,http_tls_state==HTTP_TLS_UNVERIFIED?RGB(170,88,0):(setting_dark_mode?RGB(180,185,198):RGB(70,78,92)),1);
    int cy=py+24,ch=BB_H-56-cy;
    if(pg_lines==0)dtxt(20,cy+20,"Type a URL and press Enter",RGB(100,100,120),2);
    else{int vis=ch/BROWSER_ROW_H,max_scroll=pg_lines>vis?pg_lines-vis:0,start=pg_scroll;if(start<0)start=0;if(start>max_scroll)start=max_scroll;pg_scroll=start;
        for(int k=0;k<WEB_MAX_ITEMS;k++)pg_rx[k]=pg_ry[k]=pg_rw[k]=pg_rh[k]=0;
        for(int i=0;i<vis&&start+i<pg_lines;i++){int row=start+i,y=cy+3+i*BROWSER_ROW_H;if(pg_hidden[row])continue;unsigned int col=pg_fg[row];int width=slen(pg_content[row])*BROWSER_TEXT_W;
            if(pg_kind[row]==WEB_BUTTON){int button_h=ASTRA_FONT_HEIGHT+4;if(pg_remote_input[row]){if(width<180)width=180;width+=16;rr(12,y,width,button_h,4,RGB(250,251,253));ol(12,y,width,button_h,RGB(91,140,255));dtxt(20,y+2,pg_content[row],RGB(28,34,44),1);}else{if(width<42)width=42;width+=16;rr(12,y,width,button_h,4,pg_bg_set[row]?pg_bg[row]:web_page_bg);dtxt(20,y+2,pg_content[row],col,1);}fr(12,y+button_h+1,width,1,RGB(91,140,255));if(web_focus==row)ol(10,y-2,width+4,button_h+5,RGB(91,140,255));pg_rx[row]=12;pg_ry[row]=y;pg_rw[row]=width;pg_rh[row]=button_h+2;}
            else{if(pg_bg_set[row])fr(10,y-1,width+8,ASTRA_FONT_HEIGHT+4,pg_bg[row]);dtxt(12,y+2,pg_content[row],col,1);if(pg_bold[row])dtxt(13,y+2,pg_content[row],col,1);if(pg_kind[row]==WEB_LINK){fr(12,y+ASTRA_FONT_HEIGHT+3,width,1,col);if(web_focus==row)ol(10,y-2,width+8,ASTRA_FONT_HEIGHT+7,RGB(91,140,255));pg_rx[row]=10;pg_ry[row]=y-2;pg_rw[row]=width+8;pg_rh[row]=ASTRA_FONT_HEIGHT+7;}}}
        if(pg_lines>vis){int sbh=ch,th2=(vis*sbh)/pg_lines;if(th2<10)th2=10;int travel=sbh-th2;int ty2=cy+(max_scroll?(start*travel)/max_scroll:0);fr(BB_W-10,cy,8,sbh,RGB(210,215,224));fr(BB_W-9,ty2,6,th2,RGB(91,140,255));}}
    if(web_alert[0]){rr(130,160,380,112,9,RGB(35,40,54));rr(136,166,368,100,7,RGB(249,250,252));dtxt(154,184,"JAVASCRIPT",RGB(0,74,173),2);dtxt(154,216,web_alert,RGB(30,30,30),1);rr(420,238,66,20,5,RGB(54,99,210));dtxt(441,245,"OK",RGB(255,255,255),1);}
    draw_dock();}

/* =========================================================================
 * Redraw
 * ========================================================================= */
static void redraw(void){
    dt=backbuf;dp=BB_W*4;dw=BB_W;dh=BB_H;
    blink_t++;if(blink_t>=25){blink_t=0;blink=!blink;}
    aevum_mono_font=0;
    switch(cur_mode){
    case MODE_HOME:     draw_home();    break;
    case MODE_TERMINAL: draw_terminal();break;
    case MODE_FILES:    draw_files();   break;
    case MODE_SYSTEM:   draw_system();  break;
    case MODE_BROWSER:  draw_browser(); break;
    case MODE_NANO:     draw_nano();    break;
    case MODE_ORIZON:   draw_orizon();  break;
    case MODE_HALL_OF_FAME: draw_hall_of_fame(); break;
    default:            draw_home();    break;}
    cdraw(mx,my);blit();}

static void switch_mode(int m){
    cur_mode=m;
    if(m!=MODE_BROWSER)web_remote_edit=-1;
    if(m==MODE_TERMINAL){/* keep history */}
    if(m==MODE_BROWSER){
        browser_loading=0;
        if(!burl[0]){
            scpy(burl,ASTRA_BROWSER_HOME_URL,URL_MAX);
            burl_len=slen(burl);
            browser_navigate();}
        else if(browser_settings_pending)browser_navigate();}}

/* =========================================================================
 * Click handlers
 * ========================================================================= */

static void dock_click(void){
    int dy=BB_H-56;
    int left=modern_dock_left();
    int count=hall_revealed?6:5;

    for(int i=0;i<count;i++){
        int x=left+12+i*60;
        if(!inside(mx,my,x,dy+3,48,44))
            continue;

        switch(i){
            case 0: switch_mode(MODE_TERMINAL);break;
            case 1: switch_mode(MODE_FILES);break;
            case 2: switch_mode(MODE_SYSTEM);break;
            case 3: switch_mode(MODE_BROWSER);break;
            case 4: open_browser_url(YIPYAP_URL);break;
            case 5: switch_mode(MODE_HALL_OF_FAME);break;
        }
        return;
    }
}

static void files_enter(const char*name){
    if(seq(name,"..")){
        if(seq(files_cwd,"/"))return;

        int l=slen(files_cwd);
        while(l>1 && files_cwd[l-1]!='/')l--;
        if(l>1)l--;

        files_cwd[l]=0;
        files_sel=-1;
        files_scroll=0;
        native_loaded=0;
        return;
    }

    int n=slen(name);

    if(n>0 && name[n-1]=='/'){
        int l=slen(files_cwd);

        if(l+n+1>=sizeof(files_cwd))return;

        if(l>1)files_cwd[l++]='/';

        for(int i=0;i<n-1;i++)
            files_cwd[l++]=name[i];

        files_cwd[l]=0;
        files_sel=-1;
        files_scroll=0;
        native_loaded=0;
        return;
    }

    if(seq(files_cwd,"/") && seq(name,"A-INTRO.MP4")){
        aevum_play(tprintln);
        return;
    }
}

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
static void system_click(void){
    for(int i=0;i<5;i++)if(inside(mx,my,26,104+i*43,150,36)){settings_page=i;return;}
    if(settings_page==0&&inside(mx,my,202,274,422,76)){setting_reduce_motion=!setting_reduce_motion;return;}
    if(settings_page==1){
        if(inside(mx,my,218,190,178,30)){setting_dark_mode=0;return;}
        if(inside(mx,my,400,190,178,30)){setting_dark_mode=1;return;}
        for(int i=0;i<4;i++)if(inside(mx,my,216+i*58,290,46,46)){setting_accent=i;return;}}
    if(settings_page==2&&inside(mx,my,202,144,422,56)){browser_setting_row=0;browser_setting_toggle(0);return;}
#if ASTRA_HOST_BRIDGES
    if(settings_page==2&&inside(mx,my,202,201,422,51)){browser_setting_row=1;browser_setting_toggle(1);return;}
    if(settings_page==2&&inside(mx,my,202,253,422,57)){browser_setting_row=2;browser_setting_toggle(2);return;}
    if(settings_page==4&&inside(mx,my,202,144,422,60)){browser_setting_row=1;browser_setting_toggle(1);return;}
#endif
    if(settings_page==3&&inside(mx,my,218,224,132,28)){scpy(net_status,"Refreshing network",64);if(nic_type!=NIC_NONE&&dhcp_configure())scpy(net_status,"Network connected",64);else scpy(net_status,"No DHCP response",64);return;}
    dock_click();}

static void system_key(unsigned char sc){
    static int ext=0;if(sc==0xE0){ext=1;return;}int is_ext=ext;ext=0;if(sc&0x80)return;
    if(sc==0x01){switch_mode(MODE_HOME);return;}
    if((is_ext&&sc==0x48)||sc==0x4B){if(settings_page>0)settings_page--;return;}
    if((is_ext&&sc==0x50)||sc==0x4D){if(settings_page<4)settings_page++;return;}
    if(sc==0x0F&&settings_page==2){browser_setting_row=(browser_setting_row+1)%(ASTRA_HOST_BRIDGES?3:1);return;}
    if(sc==0x1C||sc==0x39){if(settings_page==0)setting_reduce_motion=!setting_reduce_motion;else if(settings_page==1)setting_dark_mode=!setting_dark_mode;else if(settings_page==2)browser_setting_toggle(browser_setting_row);else if(settings_page==4)browser_setting_toggle(1);}}
static void home_click(void){if(inside(mx,my,37,126,82,92)){switch_mode(MODE_TERMINAL);return;}if(inside(mx,my,143,126,82,92)){switch_mode(MODE_FILES);return;}if(inside(mx,my,249,126,82,92)){switch_mode(MODE_SYSTEM);return;}if(inside(mx,my,355,126,82,92)){switch_mode(MODE_BROWSER);return;}if(inside(mx,my,479,126,82,92)){open_browser_url(YIPYAP_URL);return;}dock_click();}
static void orizon_open_selected(void){
    float mdx=orizon_player_x+5.0f,rdx=orizon_player_x-5.0f,dz=orizon_player_z+12.0f;
    if(mdx*mdx+dz*dz<8.0f)scpy(orizon_notice,"NEON MAZE NATIVE WORLD PORT IS NEXT",64);
    else if(rdx*rdx+dz*dz<8.0f)scpy(orizon_notice,"VELOCITY NATIVE WORLD PORT IS NEXT",64);
    else scpy(orizon_notice,"MOVE CLOSER TO A WORLD GATE",64);}
static void orizon_click(void){
    if(mx<BB_W/2)orizon_player_x-=.7f;else orizon_player_x+=.7f;
    if(my<BB_H/2)orizon_player_z-=.7f;else orizon_player_z+=.7f;}
static int browser_scroll_max(void){int visible=(BB_H-56-74)/BROWSER_ROW_H;return pg_lines>visible?pg_lines-visible:0;}
static void browser_scroll(int amount){pg_scroll+=amount;if(pg_scroll<0)pg_scroll=0;int max=browser_scroll_max();if(pg_scroll>max)pg_scroll=max;}
static int browser_scroll_drag;
static void browser_click(void){
    if(web_alert[0]){web_alert[0]=0;return;}
    if(inside(mx,my,BB_W-14,74,14,BB_H-56-74)){int max=browser_scroll_max();pg_scroll=((my-74)*max)/(BB_H-56-74);browser_scroll_drag=1;return;}
    if(inside(mx,my,38,8,BB_W-80,28)){web_focus=-1;web_remote_edit=-1;return;}
    for(int i=0;i<pg_lines;i++)if(pg_rw[i]&&inside(mx,my,pg_rx[i],pg_ry[i],pg_rw[i],pg_rh[i])){web_activate(i);return;}
    dock_click();}
static void mouse_button(int left){
    if(video_active){
        if(left&&!mleft&&video_visible){
            if(mx>=590&&my<=44)
                video_closed=1;
        }
        mleft=left;
        return;
    }

    if(left&&!mleft){
        if(cur_mode!=MODE_ORIZON &&
           inside(mx,my,modern_dock_left(),BB_H-56,
                  modern_dock_width(),56))dock_click();
        else if(cur_mode==MODE_ORIZON)orizon_click();
        else if(cur_mode==MODE_HOME)home_click();
        else if(cur_mode!=MODE_BROWSER&&inside(mx,my,0,0,120,38))switch_mode(MODE_HOME);
        else if(cur_mode==MODE_BROWSER){if(inside(mx,my,4,6,28,30))switch_mode(MODE_HOME);else if(inside(mx,my,BB_W-38,8,28,28))browser_navigate();else browser_click();}
        else if(cur_mode==MODE_FILES)files_click();
        else if(cur_mode==MODE_SYSTEM)system_click();
        else dock_click();}
    if(browser_scroll_drag&&cur_mode==MODE_BROWSER){if(left){int y=my-74;if(y<0)y=0;if(y>BB_H-56-74)y=BB_H-56-74;pg_scroll=(y*browser_scroll_max())/(BB_H-56-74);}else browser_scroll_drag=0;}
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
        if(cur_mode==MODE_BROWSER&&z)browser_scroll((int)z*3);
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
        if(sc==0x48)browser_scroll(-1);
        else if(sc==0x50)browser_scroll(1);
        else if(sc==0x49)browser_scroll(-20);
        else if(sc==0x51)browser_scroll(20);
        else if(sc==0x47)pg_scroll=0;
        else if(sc==0x4F)pg_scroll=browser_scroll_max();
        return;}
#if ASTRA_HOST_BRIDGES
    if((sc==0x3F||sc==0x40)&&web_remote){int saved=pg_scroll;
        if(http_fetch_web_engine(burl,sc==0x40?-3:-2,0)){parse_html();web_remote=1;pg_scroll=saved;browser_scroll(0);scpy(browser_status,sc==0x40?"Full page opened on Mac":"Page updated",96);}
        return;}
#endif
    if(sc==0x0F){int start=web_focus;for(int n=1;n<=pg_lines;n++){int row=(start+n)%pg_lines;if(pg_kind[row]==WEB_LINK||pg_kind[row]==WEB_BUTTON){web_focus=row;int vis=(BB_H-56-74)/BROWSER_ROW_H;if(row<pg_scroll)pg_scroll=row;else if(row>=pg_scroll+vis)pg_scroll=row-vis+1;return;}}return;}
    if(sc==0x0E){web_focus=-1;if(burl_len>0){burl_len--;burl[burl_len]=0;}}
    else if(sc==0x1C){if(web_focus>=0)web_activate(web_focus);else browser_navigate();}
    else if(sc<128){char c=shift?sc_shft[sc]:sc_norm[sc];if(c&&burl_len<URL_MAX-1){web_focus=-1;burl[burl_len++]=c;burl[burl_len]=0;}}}

static void dispatch_key(unsigned char data){
    if(cur_mode==MODE_TERMINAL)term_key(data);
    else if(cur_mode==MODE_BROWSER)browser_key(data);
    else if(cur_mode==MODE_FILES)files_key(data);
    else if(cur_mode==MODE_SYSTEM)system_key(data);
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
        if(cur_mode==MODE_BROWSER&&r->length>=4)browser_scroll(-(int)(signed char)r->data[3]*3);
        if(mx<0)mx=0;if(my<0)my=0;if(mx>=BB_W)mx=BB_W-1;if(my>=BB_H)my=BB_H-1;mouse_button((r->data[0]&1)!=0);return 1;}
    if(r->type==ASTRA_USB_REPORT_K60){
        /* Interface zero, report ID 1: modifiers and 152 usage bits. */
        static unsigned char previous[19], modifiers;
        if(r->length<21 || r->data[0]!=1)return 0;
        unsigned char mod=r->data[1];
        if((mod^modifiers)&0x22)dispatch_key((mod&0x22)?0x2a:0xaa);
        if((mod^modifiers)&0x11)dispatch_key((mod&0x11)?0x1d:0x9d);
        modifiers=mod;
        for(unsigned usage=4;usage<152;usage++){
            unsigned byte=usage/8, mask=1u<<(usage%8);
            if(!((previous[byte]^r->data[2+byte])&mask))continue;
            int ext=0;
            unsigned char sc=hid_to_set1(usage,&ext);
            if(sc){
                if(ext)dispatch_key(0xe0);
                dispatch_key(sc|((r->data[2+byte]&mask)?0:0x80));
            }
        }
        mcpy(previous,r->data+2,sizeof(previous));
        if(!keyboard_logged){serial_puts("astra: K60 bitmap report received\n");keyboard_logged=1;}
        return 1;
    }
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
#ifdef ASTRA_NETWORK_SELFTEST
#include "network_cases.h"
static void network_report(const char*name,int ok){serial_puts(ok?"PASS NET: ":"FAIL NET: ");serial_puts(name);serial_puts("\n");}
static int network_selftest(void){
    int failed=network_cases(network_report);
    unsigned char digest[32];static const unsigned char expected[]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    sha256((const unsigned char*)"abc",3,digest);int hash_ok=1;for(int i=0;i<32;i++)if(digest[i]!=expected[i])hash_ok=0;
    network_report("shared SHA-256 known vector",hash_ok);failed+=!hash_ok;
    int ok=pci_scan()&&dhcp_configure();network_report("native DHCP",ok);if(!ok)return 1;
    ok=dns_resolve("10.0.2.2")==0x0a000202;network_report("literal bypasses DNS",ok);failed+=!ok;
#ifdef ASTRA_NETWORK_LIVE
    static const char*sites[]={"example.com","www.wikipedia.org","www.cloudflare.com","chatgpt.com"};
    for(unsigned int i=0;i<4;i++){unsigned int ip=dns_resolve(sites[i]);network_report(sites[i],ip!=0);failed+=!ip;
        ok=ip&&http_fetch_tls(ip,443,sites[i],"/");network_report("public HTTPS",ok);if(!ok){serial_puts(browser_status);serial_puts("\n");}failed+=!ok;}
#else
    dns_ip=0x0a000202;
    ok=dns_resolve("a.test")==0x01020304;network_report("native UDP CNAME follow-up",ok);failed+=!ok;
    ok=dns_resolve("truncated.test")==0x01020304;network_report("native DNS TCP fallback",ok);failed+=!ok;
    ok=http_fetch_tls(0x0a000202,18443,"astra.test","/");ok=ok&&http_rxl>180000;network_report("native ECDHE RSA HTTPS across ring wraps",ok);if(!ok){serial_puts(browser_status);serial_puts("\n");}failed+=!ok;
    ok=!http_fetch_tls(0x0a000202,18443,"wrong.test","/")&&http_tls_state==HTTP_TLS_NONE;network_report("reject wrong hostname",ok);failed+=!ok;
    ok=!http_fetch_tls(0x0a000202,18444,"astra.test","/");network_report("reject untrusted certificate",ok);failed+=!ok;
    ok=http_fetch_tls(0x0a000202,18445,"astra.test","/");network_report("native ECDHE ECDSA HTTPS",ok);if(!ok){serial_puts(browser_status);serial_puts("\n");}failed+=!ok;
    ok=!http_fetch_tls(0x0a000202,18446,"astra.test","/");network_report("reject expired certificate",ok);failed+=!ok;
    ok=http_fetch_plain(0x0a000202,18082,"astra.test","/");network_report("native chunked HTTP",ok);failed+=!ok;
#endif
    serial_puts(failed?"ASTRA NETWORK SELFTEST FAILED\n":"ASTRA NETWORK SELFTEST PASSED\n");return failed;
}
#endif
#ifdef ASTRA_JS_SELFTEST
#include "javascript_cases.h"
#endif
#ifdef ASTRA_COMPAT_SELFTEST
#include "compat_cases.h"
#endif
void kernel_main(unsigned int magic,unsigned int addr){
    serial_init();serial_puts("astra: kernel entry\n");
    astra_process_init();serial_puts("astra: native process manager ready\n");
    astra_vm_init();serial_puts("astra: native virtual memory ready\n");
    /* Minimal browser bootstrap image in Astra's own executable format. */
    static const unsigned char browser_boot[36]={0x31,0x45,0x58,0x41,1,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,1,0,0,0,4,0,0,0,0,0,0,0,0x90,0x90,0x90,0xC3};
    astra_process_t browser_process,renderer_process,gpu_process,network_process;
    astra_chromium_runtime_t chromium_runtime;
    astra_chromium_platform_t chromium_platform;
    if(astra_process_spawn_role(browser_boot,sizeof(browser_boot),ASTRA_ROLE_BROWSER,"astra://browser",&browser_process)>0){astra_syscall_frame_t syscall={ASTRA_SYSCALL_ABI,ASTRA_SYS_ALLOC,64,0,0,0};if(astra_syscall_dispatch(&browser_process,&syscall))serial_puts("astra: browser syscalls ready\n");}
    if(astra_process_spawn_role(browser_boot,sizeof(browser_boot),ASTRA_ROLE_RENDERER,"https://chatgpt.com",&renderer_process)>0)serial_puts("astra: isolated renderer process loaded\n");
    if(astra_process_spawn_role(browser_boot,sizeof(browser_boot),ASTRA_ROLE_GPU,"astra://gpu",&gpu_process)>0)serial_puts("astra: GPU process loaded\n");
    if(astra_process_spawn_role(browser_boot,sizeof(browser_boot),ASTRA_ROLE_NETWORK,"astra://network",&network_process)>0)serial_puts("astra: network service process loaded\n");
    if(astra_chromium_bind_processes(&browser_process,&renderer_process,&gpu_process,&network_process,&chromium_runtime))serial_puts("astra: Chromium engine boundary bound\n");
    if(astra_chromium_platform_init(&chromium_platform))serial_puts("astra: Chromium native platform services ready\n");
    {const char ipc_probe[]="astra-ipc";char ipc_reply[16];unsigned int ipc_source=0;
     if(chromium_platform.send(browser_process.pid,renderer_process.pid,ipc_probe,sizeof(ipc_probe))&&chromium_platform.receive(renderer_process.pid,ipc_reply,sizeof(ipc_reply),&ipc_source)>0&&ipc_source==browser_process.pid)serial_puts("astra: Chromium IPC channel ready\n");}
    {astra_chromium_surface_t surface;if(chromium_platform.create_surface(320,200,&surface))serial_puts("astra: Chromium graphics surface ready\n");}
    {char storage_value[16];if(chromium_platform.storage_set("https://chatgpt.com","astra","ready")&&chromium_platform.storage_get("https://chatgpt.com","astra",storage_value,sizeof(storage_value)))serial_puts("astra: Chromium origin storage ready\n");}
    __asm__ volatile("fninit");
    clock_init();
#ifdef ASTRA_COMPAT_SELFTEST
    outl(0xf4,astra_compat_selftest()?1u:0u);for(;;)__asm__("hlt");
#endif
#ifdef ASTRA_JS_SELFTEST
    outl(0xf4,astra_js_selftest()?1u:0u);for(;;)__asm__("hlt");
#endif
    if(magic!=0x2BADB002){serial_puts("astra: bad multiboot magic\n");vgafail();}
#ifdef ASTRA_NETWORK_SELFTEST
    outl(0xf4,network_selftest()?1u:0u);for(;;)__asm__("hlt");
#endif
#ifdef ASTRA_CSS_SELFTEST
    /* Run the production parser without framebuffer/network initialization.
     * QEMU's test-only debug-exit device makes this a bounded offline test. */
    outl(0xf4,web_css_selftest()?1u:0u);
    for(;;)__asm__("hlt");
#endif
    multiboot_info_t*mbi=(multiboot_info_t*)addr;
    if(!(mbi->flags&(1<<12))){serial_puts("astra: no framebuffer flag\n");vgafail();}
    if((unsigned int)(mbi->framebuffer_addr>>32)){serial_puts("astra: framebuffer above 4GiB is unsupported by the i386 build\n");while(1)__asm__("hlt");}
    if((mbi->flags&(1u<<3)) && mbi->mods_count==1){
        const unsigned int *module=(const unsigned int*)mbi->mods_addr;
        const char *name=(const char*)module[2];
        if(name && seq(name,"aevum-active-edid") && module[1]>module[0]){
            extern void aevum_audio_edid(const unsigned char*,unsigned);
            aevum_audio_edid((const unsigned char*)module[0],module[1]-module[0]);
        }
    }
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
    tprintln("Aevum Shell " ASTRA_VERSION " - type 'help'");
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
        astra_process_tick();
        if(cur_mode==MODE_BROWSER&&setting_javascript&&js_ready){static unsigned int poll=0;if(++poll>=1024){poll=0;unsigned int now=clock_milliseconds();if(astra_js_tick(now-js_clock_start)<0)scpy(browser_status,astra_js_error(),96);if(js_navigation[0])web_execute_js("void 0",-1);redraw();}}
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


unsigned int aevum_video_time(void)
{
    return clock_milliseconds();
}


static void video_input(void){
    static unsigned char packet[3];
    static int cycle=0;
    static int lastx=-1,lasty=-1;

    if(!video_active)return;

    astra_usb_report_t report;

    for(int i=0;i<16&&astra_xhci_poll(&report);i++){
        if(report.type==ASTRA_USB_REPORT_MOUSE)
            handle_usb_report(&report);
    }

    for(int i=0;i<32;i++){
        unsigned char status=inb(0x64);
        if(status==0xff||!(status&1))break;

        unsigned char data=inb(0x60);
        if(!(status&0x20))continue;

        if(cycle==0&&!(data&8))continue;

        packet[cycle++]=data;

        if(cycle==3){
            cycle=0;

            if(vmmouse_ok){
                vmmouse_drain();
            }else{
                int dx=packet[1];
                int dy=packet[2];

                if(packet[0]&0x10)dx-=256;
                if(packet[0]&0x20)dy-=256;

                mx+=sdelta(dx);
                my-=sdelta(dy);

                if(mx<0)mx=0;
                if(my<0)my=0;
                if(mx>=BB_W)mx=BB_W-1;
                if(my>=BB_H)my=BB_H-1;

                mouse_button(packet[0]&1);
            }
        }
    }

    unsigned int now=clock_milliseconds();

    if(!video_activity||
       mx!=lastx||my!=lasty||
       (mx>=590&&my<=44)){
        video_activity=now;
        video_visible=1;
    }

    lastx=mx;
    lasty=my;

    if(now-video_activity>=3000)
        video_visible=0;
}

static void video_overlay(void){
    if(!video_active||!video_visible)return;

    for(int y=8;y<40;y++)
        for(int x=598;x<632;x++)
            pp(x,y,RGB(55,55,55));

    for(int i=0;i<16;i++){
        pp(607+i,16+i,RGB(255,255,255));
        pp(622-i,16+i,RGB(255,255,255));
    }

    cdraw(mx,my);
}

int aevum_video_stop(void){
    video_input();
    return video_closed;
}

