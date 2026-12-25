#ifndef AEVUM_DISPLAY64_H
#define AEVUM_DISPLAY64_H

#include "../kernel/aevum_wallpaper.h"
#include "../kernel/aevum_smooth_fonts.h"

typedef struct __attribute__((packed)) {
    unsigned char prefix[88];
    unsigned long long address;
    unsigned int pitch;
    unsigned int width;
    unsigned int height;
    unsigned char bpp;
    unsigned char type;
    unsigned char rp, rs;
    unsigned char gp, gs;
    unsigned char bp, bs;
} display_info;



static display_info *screen;

/* Native software compositor */
#define COMP_PIXELS64 (2560*1440)

static unsigned int back64[COMP_PIXELS64];
static unsigned int surface64[COMP_PIXELS64];
static unsigned int *target64;
static int buffered64;

static volatile unsigned int *fbptr64(int x,int y)
{
    if(target64)
        return target64+y*screen->width+x;

    return (volatile unsigned int *)
        (screen->address+
        (unsigned long long)y*screen->pitch+x*4);
}

static void present64(void);

static int clip_enabled64;
static int clip_x64,clip_y64,clip_w64,clip_h64;
static int running64[8];

static int inside_clip64(int x,int y)
{
    return !clip_enabled64 ||
        (x>=clip_x64 && y>=clip_y64 &&
         x<clip_x64+clip_w64 &&
         y<clip_y64+clip_h64);
}


static void pixel64(int x, int y,
                    unsigned int r,
                    unsigned int g,
                    unsigned int b)
{
    if (!inside_clip64(x,y) || x < 0 || y < 0 ||
        x >= (int)screen->width ||
        y >= (int)screen->height)
        return;

    volatile unsigned int *p =
        fbptr64(x,y);

    *p = (r << screen->rp) |
         (g << screen->gp) |
         (b << screen->bp);
}

static void wallpaper_pixel(int x, int y,
                            unsigned int *r,
                            unsigned int *g,
                            unsigned int *b)
{
    unsigned int sx = x * 640 / screen->width;
    unsigned int sy = y * 480 / screen->height;
    unsigned int i = (sy * 640 + sx) * 3;

    *r = aevum_wallpaper[i];
    *g = aevum_wallpaper[i+1];
    *b = aevum_wallpaper[i+2];
}

static void glass64(int x, int y, int w, int h, int radius)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            int dx = i < radius ? radius-i :
                     i >= w-radius ? i-(w-radius-1) : 0;

            int dy = j < radius ? radius-j :
                     j >= h-radius ? j-(h-radius-1) : 0;

            if (dx*dx + dy*dy > radius*radius)
                continue;

            if (x+i < 0 || y+j < 0 ||
                x+i >= (int)screen->width ||
                y+j >= (int)screen->height)
                continue;

            unsigned int r,g,b;
            wallpaper_pixel(x+i,y+j,&r,&g,&b);

            unsigned int light =
                (j < 2 || i < 1 || i == w-1) ? 65 : 18;

            pixel64(x+i,y+j,
                    r*65/100+light,
                    g*65/100+light,
                    b*65/100+light);
        }
    }
}


static void text64(int x, int y, const char *text)
{
    while (*text) {
        unsigned char c = *text++;

        if (c < 32 || c > 126)
            c = '?';

        const unsigned char *glyph =
            inter_regular_1[c-32];

        for (int j=0; j<16; j++) {
            for (int k=0; k<9; k++) {
                int px=x+k, py=y+j;

                if (!inside_clip64(px,py) || px<0 || py<0 ||
                    px>=(int)screen->width ||
                    py>=(int)screen->height)
                    continue;

                unsigned int a=glyph[j*9+k];

                if (!a)
                    continue;

                volatile unsigned int *p =
                    fbptr64(px,py);

                unsigned int old=*p;
                unsigned int r=(old>>screen->rp)&255;
                unsigned int g=(old>>screen->gp)&255;
                unsigned int b=(old>>screen->bp)&255;

                pixel64(px,py,
                    (r*(255-a)+255*a)/255,
                    (g*(255-a)+255*a)/255,
                    (b*(255-a)+255*a)/255);
            }
        }

        x+=9;
    }
}

static void rect64(int x,int y,int w,int h,
                   int r,int g,int b)
{
    for(int j=0;j<h;j++)
        for(int i=0;i<w;i++)
            pixel64(x+i,y+j,r,g,b);
}


#define RGB(r,g,b) (((r)<<16)|((g)<<8)|(b))

static void fr(int x,int y,int w,int h,unsigned int c)
{
    rect64(x,y,w,h,(c>>16)&255,(c>>8)&255,c&255);
}

static void ol(int x,int y,int w,int h,unsigned int c)
{
    fr(x,y,w,1,c);
    fr(x,y+h-1,w,1,c);
    fr(x,y,1,h,c);
    fr(x+w-1,y,1,h,c);
}

static void rr(int x,int y,int w,int h,int r,unsigned int c)
{
    for(int j=0;j<h;j++)
        for(int i=0;i<w;i++){
            int dx=i<r?r-i:i>=w-r?i-w+r+1:0;
            int dy=j<r?r-j:j>=h-r?j-h+r+1:0;
            if(dx*dx+dy*dy<=r*r)
                pixel64(x+i,y+j,(c>>16)&255,(c>>8)&255,c&255);
        }
}

static void dtxt(int x,int y,const char *t,unsigned int c,int sc)
{
    (void)c;
    (void)sc;
    text64(x,y,t);
}

static int mx64,my64;
static int selected64=-1;
static int hall64;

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


static int dock_count64(void)
{
    return 7+hall64;
}

static int dock_step64(int w)
{
    int step=w/dock_count64();
    return step>112?112:step;
}

static int dock_app64(int slot)
{
    static const int ids[]={0,1,2,3,4,6,7,5};
    return ids[slot];
}

static void extra_icon64(int x,int y,int app)
{
    unsigned int c=RGB(185,201,237);

    if(app==6){
        rr(x+10,y+5,28,34,4,c);
        rr(x+12,y+7,24,30,3,RGB(35,40,50));

        for(int i=0;i<4;i++)
            fr(x+16,y+12+i*6,16,2,c);
    }
    else if(app==7){
        rr(x+5,y+7,38,30,6,c);
        rr(x+7,y+9,34,26,5,RGB(35,40,50));

        for(int i=0;i<14;i++)
            fr(x+18+i,y+14+i/2,1,14-i,c);
    }
    else modern_dock_icon(x,y,app);
}






















static void dock_icons64(int w,int h)
{
    const char *names[]={
        "Terminal","Files","Settings","Browser",
        "YipYap","Hall","Nano","Playback"
    };

    int count=dock_count64();
    int step=dock_step64(w);
    int left=(w-count*step)/2;

    for(int i=0;i<count;i++){
        int app=dock_app64(i);
        int x=left+i*step;
        int y=h-60;

        extra_icon64(x+(step-48)/2,y,app);

        int n=0;
        while(names[app][n])n++;

        text64(x+(step-n*9)/2,y+43,names[app]);
        if(running64[app])
            rr(x+step/2-7,h-4,14,3,1,RGB(230,240,255));
    }
}

static int desktop64(unsigned int boot_info)
{
    if (!boot_info)
        return 0;

    if (!(*(unsigned int *)(unsigned long)boot_info
          & (1u << 12)))
        return 0;

    screen = (display_info *)(unsigned long)boot_info;

    if (!screen->address ||
        screen->type != 1 ||
        screen->bpp != 32 ||
        screen->width < 640 ||
        screen->height < 480 ||
        screen->width > 8192 ||
        screen->height > 8192 ||
        screen->pitch < screen->width*4 ||
        screen->pitch % 4 ||
        screen->address % 4 ||
        screen->rs != 8 ||
        screen->gs != 8 ||
        screen->bs != 8 ||
        screen->rp > 24 ||
        screen->gp > 24 ||
        screen->bp > 24)
        return 0;

    unsigned long long limit = 64ULL << 30;
    unsigned long long bytes =
        (unsigned long long)screen->pitch * screen->height;

    if (screen->address >= limit ||
        bytes > limit-screen->address)
        return 0;

    for (unsigned int y=0; y<screen->height; y++) {
        for (unsigned int x=0; x<screen->width; x++) {
            unsigned int r,g,b;
            wallpaper_pixel(x,y,&r,&g,&b);
            pixel64(x,y,r,g,b);
        }
    }

    int w = screen->width;
    int h = screen->height;

    /* Translucent top bar */
    glass64(0,0,w,24,0);

    /* Rounded desktop dock */
    glass64(0,h-64,w,64,0);


    text64(14,4,"Aevum OS");
    text64(w-216,4,"Etna v0.9 | 64-bit");

    dock_icons64(w,h);

    __asm__ volatile("sfence" ::: "memory");

    return 1;
}

static const unsigned short CO[24]={
    0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00,
    0xFF80,0xFFC0,0xFFE0,0xFFF0,0xFFF8,0xFFFC,0xFFFE,0xFFFF,
    0xFFC0,0xFEC0,0xF700,0xE380,0xC180,0x80C0,0x00C0,0x0000};
static const unsigned short CF[24]={
    0x0000,0x4000,0x6000,0x7000,0x7800,0x7C00,0x7E00,0x7F00,
    0x7F80,0x7FC0,0x7FE0,0x7FF0,0x7FF8,0x7FFC,0x7FFE,0x3FFE,
    0x1F80,0x0F80,0x0700,0x0300,0x0100,0x0040,0x0000,0x0000};

static unsigned int cursor_saved64[24][16];
static int cursor_visible64;
static int cursor_x64,cursor_y64;




static void present_cursor64(void)
{
    cursor_x64=mx64;
    cursor_y64=my64;

    for(int y=0;y<24;y++)
        for(int x=0;x<16;x++){

            int px=mx64+x;
            int py=my64+y;

            if(px<0 || py<0 ||
               px>=(int)screen->width ||
               py>=(int)screen->height)
                continue;

            cursor_saved64[y][x]=
                back64[py*screen->width+px];
        }

    cursor_visible64=1;
}

static void present64(void)
{
    if(!buffered64)return;

    for(unsigned int y=0;y<screen->height;y++){

        volatile unsigned int *dst=
            (volatile unsigned int *)
            (screen->address+
             (unsigned long long)y*screen->pitch);

        unsigned int *src=
            back64+y*screen->width;

        int cy=(int)y-my64;

        if(cy<0 || cy>=24){
            for(unsigned int x=0;x<screen->width;x++)
                dst[x]=src[x];
        }else{
            for(unsigned int x=0;x<screen->width;x++){

                int cx=(int)x-mx64;
                unsigned int colour=src[x];

                if(cx>=0 && cx<16){
                    unsigned int bit=0x8000u>>cx;

                    if(CF[cy]&bit)
                        colour=
                            (255u<<screen->rp)|
                            (255u<<screen->gp)|
                            (255u<<screen->bp);
                    else if(CO[cy]&bit)
                        colour=0;
                }

                dst[x]=colour;
            }
        }
    }

    present_cursor64();

    __asm__ volatile("sfence" ::: "memory");
}

static void cursor_restore64(void)
{
    if(!cursor_visible64)return;

    for(int y=0;y<24;y++)
        for(int x=0;x<16;x++)
            if(cursor_x64+x<(int)screen->width &&
               cursor_y64+y<(int)screen->height)
                *fbptr64(cursor_x64+x,cursor_y64+y)
                    =cursor_saved64[y][x];

    cursor_visible64=0;
}

static void cursor_draw64(void)
{
    if(cursor_visible64 &&
       cursor_x64==mx64 &&
       cursor_y64==my64)
        return;
    cursor_x64=mx64;
    cursor_y64=my64;

    for(int y=0;y<24;y++)
        for(int x=0;x<16;x++){
            if(mx64+x>=(int)screen->width ||
               my64+y>=(int)screen->height)continue;

            cursor_saved64[y][x]=*fbptr64(mx64+x,my64+y);

            unsigned int bit=0x8000u>>x;

            if(CF[y]&bit)
                pixel64(mx64+x,my64+y,255,255,255);
            else if(CO[y]&bit)
                pixel64(mx64+x,my64+y,0,0,0);
        }

    cursor_visible64=1;
}

static unsigned char input_in64(unsigned short p)
{
    unsigned char v;
    __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));
    return v;
}

static void input_out64(unsigned short p,unsigned char v)
{
    __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));
}

static int input_wait64(void)
{
    for(unsigned int i=0;i<1000000;i++)
        if(!(input_in64(0x64)&2))return 1;
    return 0;
}

static int input_read64(unsigned char *v)
{
    for(unsigned int i=0;i<1000000;i++)
        if(input_in64(0x64)&1){
            *v=input_in64(0x60);
            return 1;
        }
    return 0;
}

static int input_cmd64(unsigned char v)
{
    if(!input_wait64())return 0;
    input_out64(0x64,v);
    return 1;
}

static int input_data64(unsigned char v)
{
    if(!input_wait64())return 0;
    input_out64(0x60,v);
    return 1;
}

static int mouse_cmd64(unsigned char v)
{
    unsigned char ack;
    return input_cmd64(0xd4) &&
           input_data64(v) &&
           input_read64(&ack) && ack==0xfa;
}

static int mouse_init64(void)
{
    unsigned char cfg;

    for(int i=0;i<256 && (input_in64(0x64)&1);i++)
        input_in64(0x60);

    if(!input_cmd64(0xae))return 0;
    if(!input_cmd64(0xa8))return 0;
    if(!input_cmd64(0x20))return 0;
    if(!input_read64(&cfg))return 0;

    cfg=(cfg&~0x33)|0x40;

    if(!input_cmd64(0x60))return 0;
    if(!input_data64(cfg))return 0;

    return mouse_cmd64(0xf6) &&
           mouse_cmd64(0xf4);
}

static void dock_refresh64(void)
{
    int w=screen->width,h=screen->height;
    glass64(0,h-64,w,64,0);
    dock_icons64(w,h);
}


static unsigned long long ticks64(void)
{
    unsigned int lo,hi;
    __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
    return ((unsigned long long)hi<<32)|lo;
}

static unsigned long long ticks_ms64;

static void timer_init64(void)
{
    unsigned char old=input_in64(0x61);

    input_out64(0x61,old&~3);
    input_out64(0x43,0xb0);
    input_out64(0x42,0x9c);
    input_out64(0x42,0x2e);

    unsigned long long start=ticks64();

    input_out64(0x61,(old&~2)|1);

    unsigned int i;
    for(i=0;i<10000000;i++){
        if(input_in64(0x61)&32)break;
        __asm__ volatile("pause");
    }

    unsigned long long elapsed=ticks64()-start;
    input_out64(0x61,old);

    if(i<10000000 && elapsed>10000)
        ticks_ms64=elapsed/10;
}

static unsigned long long now_ms64(void)
{
    return ticks_ms64?ticks64()/ticks_ms64:0;
}

#include "scheduler64.h"
#include "desktop_apps.h"

unsigned int media_clock64(void)
{
    return (unsigned int)now_ms64();
}

void media_yield64(void)
{
    task_yield64();
}



#include "usb64.h"

static void input_loop64(void)
{
    unsigned char packet[3];
    int cycle=0,pressed=0,right_pressed=0;

    mx64=screen->width/2;
    my64=screen->height/2;


    buffered64=
        (unsigned long long)screen->width*
        screen->height<=COMP_PIXELS64;

    timer_init64();
    mouse_init64();
    scene64();
    cursor_draw64();

    unsigned int clock_poll=0;


    for(;;){
        
        usb_poll64();
        browser_service64();

        int browser_was_busy=browser_busy64;

        task_step64();
        if(bash_drawn64!=bash_revision64){
            bash_drawn64=bash_revision64;
            if(windows64[0].opened && !windows64[0].minimised){
                cursor_restore64();
                scene64();
                cursor_draw64();
            }
        }

        static unsigned int last_media_frame=0;
        static unsigned int last_media_revision=0;
        static unsigned int last_media_draw=0;

        unsigned int media_now=now_ms64();
        unsigned int media_frame=media_frame_number64();

        if(playback_busy64 && media_active64()){
            if(!playback_started64){
                playback_started64=media_now;
                playback_status64="Playing";
                playback_revision64++;
            }

            playback_elapsed64=
                media_now-playback_started64;
        }

        if(windows64[7].opened &&
           !windows64[7].minimised &&
           (last_media_frame!=media_frame ||
            last_media_revision!=playback_revision64) &&
           media_now-last_media_draw>=16){

            last_media_frame=media_frame;
            last_media_revision=playback_revision64;
            last_media_draw=media_now;

            scene64();
        }


        static unsigned int browser_last_draw=0;

        if((browser_busy64||browser_was_busy)&&
           (now_ms64()-browser_last_draw>=100||
            browser_was_busy!=browser_busy64)){

            browser_last_draw=now_ms64();

            scene64();
        }


        if(animation64.active &&
           now_ms64()-last_frame64>=16){
            last_frame64=now_ms64();
            scene64();
        }

        unsigned char status=input_in64(0x64);

        if(status==0xff || !(status&1)){
            if(++clock_poll>=1000000){
                clock_poll=0;
                cursor_restore64();
                topbar64();
                cursor_draw64();
            }
            __asm__ volatile("pause");
            continue;
        }

        unsigned char data=input_in64(0x60);

        if(status&0x20){
            if(!cycle && !(data&8))continue;

            packet[cycle++]=data;

            if(cycle!=3)continue;
            cycle=0;

            if(packet[0]&0xc0)continue;

            cursor_restore64();


            mx64+=(int)packet[1]-
                  ((packet[0]&0x10)?256:0);

            my64-=(int)packet[2]-
                  ((packet[0]&0x20)?256:0);

            if(mx64<0)mx64=0;
            if(my64<0)my64=0;

            if(mx64>=(int)screen->width)
                mx64=screen->width-1;

            if(my64>=(int)screen->height)
                my64=screen->height-1;

            if((packet[0]&1) && !pressed)
                click64();
            else if((packet[0]&1) && dragging64>=0)
                move_window64();

            if(!(packet[0]&1))
                dragging64=-1;

            if((packet[0]&2) && !right_pressed)
                right_click64();

            pressed=packet[0]&1;
            right_pressed=packet[0]&2;



            cursor_draw64();

        
        }else if(panel64){
            if(data==0x01){
                cursor_restore64();
                panel64=0;
                scene64();
                cursor_draw64();
            }

        }else if(app64==0){

            cursor_restore64();
            terminal_key64(data);
            scene64();
            cursor_draw64();

        
        }else if(app64==1 || app64==3 ||
                 app64==4 || app64==6 ||
                 app64==7){

            cursor_restore64();
            other_app_key64(data);
            scene64();
            cursor_draw64();

        }else if((app64==2 || app64==5) && data==1){

            cursor_restore64();
            close_window64(app64);
            scene64();
            cursor_draw64();

        }else if(data==0x4b || data==0x4d ||
                 data==0x01){

            cursor_restore64();

            if(data==0x4b)
                selected64=selected64<=0?4:selected64-1;

            if(data==0x4d)
                selected64=(selected64+1)%5;

            if(data==0x01)
                selected64=-1;

            dock_refresh64();
            cursor_draw64();
        }
    }
}

#endif

