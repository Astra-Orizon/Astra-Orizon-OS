
static unsigned int my_ip;
static int nic_type;
static char net_status[64];

static const char *ethernet_status64(void){
    if(my_ip)return "Connected";
    if(nic_type)return "Not connected";
    return "Driver unavailable";
}

static const char *ethernet_driver64(void){
    if(nic_type)return net_status;
    return "Ethernet driver unavailable";
}

#ifndef AEVUM_DESKTOP_APPS_H
#define AEVUM_DESKTOP_APPS_H


static unsigned long long ram_mib64;
static char cpu_name64[49];

static void number64(unsigned long long n,char *s)
{
    char tmp[24];
    int i=0,j=0;
    do{
        tmp[i++]='0'+n%10;
        n/=10;
    }while(n);
    while(i)s[j++]=tmp[--i];
    s[j]=0;
}

static void cpuid64(unsigned int leaf,unsigned int *r)
{
    __asm__ volatile("cpuid"
        :"=a"(r[0]),"=b"(r[1]),
         "=c"(r[2]),"=d"(r[3])
        :"a"(leaf),"c"(0));
}

static void hardware_info64(void)
{
    unsigned int r[4];
    cpuid64(0x80000000,r);

    if(r[0]>=0x80000004){
        for(int i=0;i<3;i++){
            cpuid64(0x80000002+i,r);
            for(int j=0;j<16;j++)
                cpu_name64[i*16+j]=
                    (r[j/4]>>((j%4)*8))&255;
        }
    }else{
        cpuid64(0,r);
        unsigned int vendor[3]={r[1],r[3],r[2]};
        for(int j=0;j<12;j++)
            cpu_name64[j]=
                (vendor[j/4]>>((j%4)*8))&255;
    }
}



static int shift64,ctrl64;

static int app64=-1;
static int motion64=0;


/* AEVUM_WINDOW_MANAGER */

typedef struct {
    int x,y,w,h;
    int rx,ry,rw,rh;
    int opened,minimised,maximised;
    unsigned int order;
} window64;

static window64 windows64[8];

static unsigned int order64;

typedef struct {
    int id,active;
    int sx,sy,sw,sh;
    int ex,ey,ew,eh;
    int duration;
    unsigned long long start;
    window64 source;
} transition64;

static transition64 animation64;
static unsigned long long last_frame64;
static unsigned long long last_click64;
static int last_title64=-1;
static int last_click_x64,last_click_y64;

static void dock_target64(int id,int *x,int *y)
{
    int count=dock_count64();
    int step=dock_step64(screen->width);
    int left=(screen->width-count*step)/2;

    *x=screen->width/2;
    *y=screen->height-38;

    for(int i=0;i<count;i++)
        if(dock_app64(i)==id)
            *x=left+i*step+step/2;
}

static void animate64(int id,window64 source,
                      int sx,int sy,int sw,int sh,
                      int ex,int ey,int ew,int eh,
                      int duration)
{
    animation64.active=0;

    if(motion64 || !buffered64 || !ticks_ms64)
        return;

    animation64.id=id;
    animation64.source=source;
    animation64.sx=sx;
    animation64.sy=sy;
    animation64.sw=sw;
    animation64.sh=sh;
    animation64.ex=ex;
    animation64.ey=ey;
    animation64.ew=ew;
    animation64.eh=eh;
    animation64.duration=duration;
    animation64.start=now_ms64();
    animation64.active=1;
    last_frame64=0;
}

static int drawing64=-1;
static int dragging64=-1;
static int drag_mode64;
static int drag_x64,drag_y64;
static int drag_w64,drag_h64;
static int drag_mx64,drag_my64;
static int menu64=-1;
static int menu_x64,menu_y64;

static int min64(int a,int b)
{
    return a<b?a:b;
}

static int max64(int a,int b)
{
    return a>b?a:b;
}

static int clamp64(int n,int lo,int hi)
{
    if(hi<lo)hi=lo;
    return max64(lo,min64(n,hi));
}

static window64 *current_window64(void)
{
    return &windows64[drawing64>=0?drawing64:app64];
}

static int window_width64(void)
{
    return current_window64()->w;
}

static int window_height64(void)
{
    return current_window64()->h;
}

static int window_left64(void)
{
    return current_window64()->x;
}

static int window_top64(void)
{
    return current_window64()->y;
}

static void focus_window64(int id)
{
    app64=id;
    windows64[id].order=++order64;
    shift64=ctrl64=0;
}

static void next_focus64(void)
{
    app64=-1;
    unsigned int best=0;

    for(int i=0;i<8;i++){
        if(windows64[i].opened &&
           !windows64[i].minimised &&
           windows64[i].order>=best){
            best=windows64[i].order;
            app64=i;
        }
    }
}

static void open_window64(int id)
{
    window64 *v=&windows64[id];
    int entering=!v->opened || v->minimised;

    if(!v->opened){
        int sw=screen->width;
        int sh=screen->height;

        v->w=min64(sw-24,760);
        v->h=min64(sh-100,520);

        v->x=clamp64(24+id*22,0,sw-v->w);
        v->y=clamp64(36+id*18,24,sh-64-v->h);

        v->opened=1;
        v->maximised=0;
    }


    v->minimised=0;
    focus_window64(id);

    if(entering){
        int x,y;
        dock_target64(id,&x,&y);
        animate64(id,*v,x-12,y-12,24,24,
                  v->x,v->y,v->w,v->h,300);
    }
}


extern int aevum_play(void (*print)(const char *));
extern void js_console64(const char *);

extern void media_reset64(void);
extern void media_cancel64(void);
extern int media_active64(void);
extern unsigned int media_frame_number64(void);

extern const unsigned int *media_pixels64(
    unsigned int *,unsigned int *);

static int playback_busy64;
static unsigned int playback_started64;
static unsigned int playback_elapsed64;
static unsigned int playback_revision64;

static const char *playback_status64="Ready";

static void playback_log64(const char *message)
{
    js_console64(message);
    js_console64("\r\n");
}

static void playback_task64(void)
{
    playback_status64="Opening MP4...";
    playback_revision64++;

    int result=aevum_play(playback_log64);

    playback_busy64=0;
    playback_status64=result==0
        ?"Playback ended"
        :"Playback ended - see console";

    playback_revision64++;
}

static void playback_toggle64(void)
{
    if(playback_busy64){
        media_cancel64();
        playback_status64="Stopping...";
        playback_revision64++;
        return;
    }

    if(task_active64){
        playback_status64="Another task is running";
        playback_revision64++;
        return;
    }

    if(!ticks_ms64){
        playback_status64="Playback clock unavailable";
        playback_revision64++;
        return;
    }

    media_reset64();

    playback_elapsed64=0;
    playback_started64=0;
    playback_busy64=1;
    playback_status64="Loading media...";

    if(!task_start64(playback_task64)){
        playback_busy64=0;
        playback_status64="Scheduler unavailable";
    }

    playback_revision64++;
}

static void playback_time_text64(
    char *out,unsigned int milliseconds)
{
    unsigned int seconds=milliseconds/1000;
    unsigned int minutes=(seconds/60)%100;

    seconds%=60;

    out[0]='0'+minutes/10;
    out[1]='0'+minutes%10;
    out[2]=':';
    out[3]='0'+seconds/10;
    out[4]='0'+seconds%10;
    out[5]=0;
}


static void close_window64(int id)
{
    if(id==7 && playback_busy64)
        media_cancel64();

    window64 v=windows64[id];

    if(v.opened && !v.minimised)
        animate64(id,v,v.x,v.y,v.w,v.h,
                  v.x,screen->height+20,v.w,v.h,280);

    windows64[id].opened=0;
    windows64[id].minimised=0;
    windows64[id].maximised=0;

    if(app64==id)next_focus64();
}

static void minimise_window64(int id)
{

    window64 v=windows64[id];
    int x,y;
    dock_target64(id,&x,&y);

    animate64(id,v,v.x,v.y,v.w,v.h,
              x-12,y-12,24,24,300);

    windows64[id].minimised=1;

    if(app64==id)next_focus64();
}

static void maximise_window64(int id)
{
    window64 *v=&windows64[id];


    window64 old=*v;

    if(v->maximised){
        v->x=v->rx;
        v->y=v->ry;
        v->w=v->rw;
        v->h=v->rh;
        v->maximised=0;
    }else{
        v->rx=v->x;
        v->ry=v->y;
        v->rw=v->w;
        v->rh=v->h;

        v->x=0;
        v->y=24;
        v->w=screen->width;
        v->h=screen->height-88;
        v->maximised=1;
    }


    focus_window64(id);

    animate64(id,*v,old.x,old.y,old.w,old.h,
              v->x,v->y,v->w,v->h,250);
}

static char command64[128];
static int command_len64;
static char output64[64][128];
static int output_count64;
static unsigned char command_row64[64];


static unsigned char rtc64(unsigned char reg)
{
    input_out64(0x70,reg|0x80);
    return input_in64(0x71);
}

static int clock_text64(char *s)
{
    unsigned int h=0,m=0,mode=0;
    int valid=0;

    for(int a=0;a<8;a++){
        if(rtc64(10)&128)continue;

        h=rtc64(4);
        m=rtc64(2);
        mode=rtc64(11);

        if(!(rtc64(10)&128) &&
           h==rtc64(4) && m==rtc64(2)){
            valid=1;
            break;
        }
    }

    if(!valid)return 0;

    int pm=h&128;
    h&=127;

    if(!(mode&4)){
        h=(h&15)+(h>>4)*10;
        m=(m&15)+(m>>4)*10;
    }

    if(!(mode&2))
        h=(h%12)+(pm?12:0);

    if(h>23||m>59)return 0;

    s[0]='0'+h/10;
    s[1]='0'+h%10;
    s[2]=':';
    s[3]='0'+m/10;
    s[4]='0'+m%10;
    s[5]=0;

    return 1;
}


static int panel64=0;

static int panel_hit64(int x,int y,int w,int h)
{
    return mx64>=x && mx64<x+w &&
           my64>=y && my64<y+h;
}

static void panel_button64(
    int x,int y,int w,const char *label,int active)
{
    rr(x,y,w,34,8,
       active?RGB(65,91,125):RGB(55,61,72));
    text64(x+12,y+9,label);
}

static void panel_draw64(void)
{
    if(!panel64)return;

    int w=screen->width;
    int x=w-332;
    int y=32;

    glass64(x,y,320,270,16);

    if(panel64==1){
        text64(x+18,y+16,"Network");

        rr(x+12,y+44,296,88,12,
           RGB(40,48,62));

        text64(x+24,y+56,"Wi-Fi");
        rr(x+250,y+52,44,24,12,
           RGB(100,105,115));
        rr(x+253,y+55,18,18,9,
           RGB(225,225,230));

        text64(x+24,y+92,
               "Driver unavailable");

        rr(x+12,y+140,296,76,12,
           RGB(40,48,62));

        
text64(x+24,y+152,"Ethernet");

        rr(x+250,y+148,44,24,12,
           my_ip?RGB(48,165,92):RGB(100,105,115));

        rr(x+(my_ip?273:253),y+151,18,18,9,
           RGB(245,245,250));

        text64(x+24,y+184,
               ethernet_status64());

        panel_button64(x+12,y+228,296,
                       "Network settings",1);
    }
    else if(panel64==2){
        text64(x+18,y+16,"Sound");

        rr(x+12,y+48,296,90,12,
           RGB(40,48,62));

        text64(x+24,y+62,"Volume");
        rr(x+24,y+94,270,6,3,
           RGB(115,120,130));

        text64(x+18,y+158,"Audio output");
        text64(x+18,y+186,
               "HDA driver unavailable");

        panel_button64(x+12,y+228,296,
                       "Sound settings",1);
    }
    else if(panel64==3){
        char time[6]="--:--";
        clock_text64(time);

        text64(x+18,y+16,"Date and time");
        rr(x+12,y+48,296,70,12,
           RGB(40,48,62));

        text64(x+24,y+62,"System clock");
        text64(x+24,y+88,time);

        text64(x+18,y+150,
               "Hardware RTC");
        text64(x+18,y+178,
               "Local clock reading");
    }
    else if(panel64==4){
        text64(x+18,y+16,"Power");

        panel_button64(x+12,y+48,296,
                       "Lock - unavailable",0);
        panel_button64(x+12,y+88,296,
                       "Suspend - unavailable",0);
        panel_button64(x+12,y+128,296,
                       "Log out - unavailable",0);
        panel_button64(x+12,y+168,296,
                       "Restart...",1);
        panel_button64(x+12,y+208,296,
                       "Shut down - unavailable",0);
    }
    else if(panel64==5){
        text64(x+18,y+16,"Restart Aevum OS?");
        text64(x+18,y+62,
               "Unsaved changes will be lost.");

        panel_button64(x+12,y+120,296,
                       "Cancel",0);
        panel_button64(x+12,y+168,296,
                       "Restart now",1);
    }
    else if(panel64==6){
        text64(x+18,y+16,"Restart unavailable");
        text64(x+18,y+62,
               "Reset controller did not respond.");
        panel_button64(x+12,y+168,296,
                       "Close",0);
    }
}

static void topbar64(void)
{
    int w=screen->width;
    char time[6]="--:--";

    clock_text64(time);

    glass64(0,0,w,24,0);
    text64(14,4,"Aevum OS");
    text64(w/2-40,4,"Etna v0.9");
    text64(w-80,4,time);

    
/* Native Ethernet status */
    unsigned int c=RGB(220,230,240);

    if(nic_type){
        int nx=w-116;
        int ny=5;

        ol(nx,ny,20,13,c);
        fr(nx+3,ny+10,14,3,c);
        fr(nx+7,ny+13,6,3,c);

        for(int i=0;i<8;i++)
            fr(nx+3+i*2,ny+2,1,4,c);

        if(!my_ip){
            for(int i=0;i<17;i++)
                pixel64(nx+i,ny+i,220,220,220);
        }
    }else{
        ol(w-113,6,15,12,c);
        fr(w-110,18,9,2,c);

        for(int i=0;i<17;i++)
            pixel64(w-114+i,4+i,220,220,220);
    }

    /* Power symbol */
    for(int y=-8;y<=8;y++)
        for(int x=-8;x<=8;x++){
            int d=x*x+y*y;
            if(d>=42 && d<=64 &&
               !(y<0 && x>=-2 && x<=2))
                pixel64(w-15+x,12+y,255,255,255);
        }

    fr(w-16,3,2,9,RGB(255,255,255));

    unsigned int sound=RGB(235,240,250);
    fr(w-151,9,5,7,sound);

    for(int i=0;i<6;i++)
        fr(w-146+i,9-i/2,1,7+i,sound);

    ol(w-138,7,5,11,sound);

}

static int equal64(const char *a,const char *b)
{
    while(*a && *a==*b){a++;b++;}
    return *a==*b;
}

static void terminal_print64(const char *s)
{
    if(output_count64==64){
        for(int i=0;i<63;i++)
            for(int j=0;j<128;j++)
                output64[i][j]=output64[i+1][j];
        for(int k=0;k<63;k++)
    command_row64[k]=command_row64[k+1];
output_count64=63;
    }

    int i=0;
    while(s[i] && i<127){
        output64[output_count64][i]=s[i];
        i++;
    }

    command_row64[output_count64]=0;
output64[output_count64++][i]=0;
}

#include "desktop_bash64.inc"

extern void lua_terminal64(
    const char *,void (*)(const char *)
);

extern void lua_reset64(void);

static void terminal_run64(void)
{
    command64[command_len64]=0;
    if(equal64(command64,"bash")){
        command_len64=0;command64[0]=0;
        desktop_bash_start64();
        return;
    }

    if(equal64(command64,"clear")){
        output_count64=0;
    }else{
        terminal_print64(command64);
command_row64[output_count64-1]=1;

        if(equal64(command64,"lua reset")){
            lua_reset64();
            terminal_print64("Lua session reset");
        }else if(equal64(command64,"lua")){
            terminal_print64("Lua 5.5.1");
            terminal_print64("Usage: lua <code>");
            terminal_print64("Example: lua print(42)");
            terminal_print64("Reset: lua reset");
        }else if(command64[0]=='l' &&
                 command64[1]=='u' &&
                 command64[2]=='a' &&
                 command64[3]==' '){
            lua_terminal64(command64+4,
                           terminal_print64);
        }else if(equal64(command64,"free")){
            char n[24];
            number64(ram_mib64,n);
            terminal_print64("Boot-available RAM (MiB):");
            terminal_print64(n);
        }else if(equal64(command64,"cpu")){
            terminal_print64(cpu_name64);
        }else if(equal64(command64,"settings")){
            open_window64(2);
        }else if(equal64(command64,"reveal")){
            hall64=1;
            terminal_print64("History revealed.");
        }else if(equal64(command64,"hide")){
            hall64=0; close_window64(5);
            terminal_print64("History concealed.");
        }else if(equal64(command64,"home")){
            close_window64(0);
        }else if(equal64(command64,"hostname")){
            terminal_print64("aevum");
        }else if(equal64(command64,"help")){
            terminal_print64("Available commands:");
            terminal_print64("help clear echo version");
            terminal_print64("uname time exit");
            terminal_print64("free cpu settings");
            terminal_print64("hostname home");
            terminal_print64("lua lua reset");
            terminal_print64("bash - GNU Bash 5.3");
        }else if(equal64(command64,"version")){
            terminal_print64("Aevum OS - Etna v0.9");
        }else if(equal64(command64,"uname")){
            terminal_print64("Aevum OS x86_64");
        }else if(equal64(command64,"time")){
            char t[6]="--:--";
            clock_text64(t);
            terminal_print64(t);
        }else if(equal64(command64,"exit")){
            close_window64(0);
        }else if(command64[0]=='e' &&
                 command64[1]=='c' &&
                 command64[2]=='h' &&
                 command64[3]=='o' &&
                 command64[4]==' '){
            terminal_print64(command64+5);
        }else if(command_len64){
            terminal_print64("Command not found");
        }
    }

    command_len64=0;
    command64[0]=0;
}

static void terminal_key64(unsigned char sc)
{
    static const char normal[128]={
        [2]='1',[3]='2',[4]='3',[5]='4',
        [6]='5',[7]='6',[8]='7',[9]='8',
        [10]='9',[11]='0',[12]='-',[13]='=',
        [16]='q',[17]='w',[18]='e',[19]='r',
        [20]='t',[21]='y',[22]='u',[23]='i',
        [24]='o',[25]='p',[26]='[',[27]=']',
        [30]='a',[31]='s',[32]='d',[33]='f',
        [34]='g',[35]='h',[36]='j',[37]='k',
        [38]='l',[39]=';',[40]='\'',
        [41]='`',[86]='\\',[43]='\\',[44]='z',[45]='x',[46]='c',
        [47]='v',[48]='b',[49]='n',[50]='m',
        [51]=',',[52]='.',[53]='/',[57]=' '
    };

    if(sc==0x2a||sc==0x36){shift64=1;return;}
    if(sc==0xaa||sc==0xb6){shift64=0;return;}
    if(sc==0x1d){ctrl64=1;return;}
    if(sc==0x9d){ctrl64=0;return;}
    if(sc&128)return;
    if(bash_busy64){
        if(sc==1){close_window64(0);return;}
        if(ctrl64){
            if(sc==0x2e)desktop_bash_key64(3);
            else if(sc==0x20)desktop_bash_key64(4);
            else if(sc==0x16)desktop_bash_key64(21);
            else if(sc==0x26){output_count64=0;bash_revision64++;}
            return;
        }
        if(sc==0x1c){desktop_bash_key64('\n');return;}
        if(sc==0x0e){desktop_bash_key64(127);return;}
        if(sc==0x0f){desktop_bash_key64('\t');return;}
    }

    if(sc==1){close_window64(0);return;}

    if(ctrl64 && sc==0x26){
        output_count64=0;
        return;
    }

    if(ctrl64 && sc==0x2e){
        command_len64=0;
        command64[0]=0;
        return;
    }

    if(sc==0x1c){
        terminal_run64();
        return;
    }

    if(sc==0x0e){
        if(command_len64)
            command64[--command_len64]=0;
        return;
    }

    char c=normal[sc];

    if(shift64){
        static const char shifted[128]={
            [2]='!',[3]='"',[4]='#',[5]='$',
            [6]='%',[7]='^',[8]='&',
            [9]='*',[10]='(',[11]=')',
            [12]='_',[13]='+',
            [26]='{',[27]='}',
            [39]=':',[40]='@',
            [41]='~',[43]='|',
            [51]='<',[52]='>',[53]='?',
            [86]='|'
        };

        if(shifted[sc])
            c=shifted[sc];
        else if(c>='a' && c<='z')
            c-=32;
    }

    if(bash_busy64){if(c)desktop_bash_key64((unsigned char)c);return;}
    if(c && command_len64<127){
        command64[command_len64++]=c;
        command64[command_len64]=0;
    }
}

static void clipped_text64(int x,int y,
                           const char *s,int cols)
{
    char line[128];
    int i=0;

    while(s[i] && i<cols && i<127){
        line[i]=s[i];
        i++;
    }

    line[i]=0;
    text64(x,y,line);
}


static void colour_text64(int x,int y,const char *s,
                          unsigned int colour,int scale);
static void terminal_window64(void)
{
    int w=window_width64();
    int h=window_height64();

    

    int x=window_left64();
    int y=window_top64();

    rr(x,y,w,h,12,RGB(0,0,0));
    rr(x,y,w,30,10,RGB(38,43,53));




    int cols=(w-24)/9;
    int rows=(h-70)/18;
    int first=output_count64-rows;

    if(first<0)first=0;

    for(int i=first;i<output_count64;i++){
        char line[128];
        int k=0;
        while(output64[i][k] && k<cols && k<127){
            line[k]=output64[i][k];
            k++;
        }
        line[k]=0;
        colour_text64(x+12,y+42+(i-first)*18,line,
            command_row64[i]?RGB(0,255,0):
            RGB(255,255,255),1);
    }

    int py=y+h-26;
    if(bash_busy64){
        int visible=cols>1?cols-1:1;
        int start=bash_line_len64>visible?bash_line_len64-visible:0;
        colour_text64(x+12,py,bash_line64+start,RGB(0,255,0),1);
        int cx=x+12+(bash_line_len64-start)*9;
        if(cx<x+w-4)fr(cx,py,2,16,RGB(0,255,0));
        return;
    }
    colour_text64(x+12,py,"aevum> ",RGB(0,255,0),1);

    int visible=cols-7;
    int start=command_len64-visible;

    if(start<0)start=0;

    colour_text64(x+75,py,command64+start,RGB(0,255,0),1);

    int cx=x+75+(command_len64-start)*9;

    if(cx<x+w-4)
        fr(cx,py,2,16,RGB(0,255,0));
}



static int settings_page64;

static void colour_text64(int x,int y,const char *s,
                          unsigned int c,int scale)
{
    while(*s){
        unsigned char ch=*s++;
        if(ch<32||ch>126)ch='?';

        const unsigned char *g=inter_regular_1[ch-32];

        for(int j=0;j<16*scale;j++)
            for(int k=0;k<9*scale;k++){
                int px=x+k,py=y+j;

                if(!inside_clip64(px,py)||px<0||py<0||
                   px>=(int)screen->width||
                   py>=(int)screen->height)continue;

                unsigned int a=g[(j/scale)*9+k/scale];

                if(!a)continue;

                volatile unsigned int *p=fbptr64(px,py);
                unsigned int old=*p;

                unsigned int r=
                    (((old>>screen->rp)&255)*(255-a)
                     +((c>>16)&255)*a)/255;

                unsigned int gr=
                    (((old>>screen->gp)&255)*(255-a)
                     +((c>>8)&255)*a)/255;

                unsigned int b=
                    (((old>>screen->bp)&255)*(255-a)
                     +(c&255)*a)/255;

                pixel64(px,py,r,gr,b);
            }

        x+=9*scale;
    }
}

static void centred64(int x,int y,int w,
                       const char *s,unsigned int c,int scale)
{
    int n=0;
    while(s[n])n++;

    colour_text64(x+(w-n*9*scale)/2,y,s,c,scale);
}

static void hall_window64(void)
{
    int w=window_width64();
    

    int x=window_left64(),y=window_top64();
    int h=window_height64();

    unsigned int gold=RGB(221,182,93);
    unsigned int white=RGB(240,237,229);

    rr(x,y,w,h,16,RGB(16,17,22));



    modern_dock_icon(x+w/2-24,y+32,5);

    centred64(x,y+78,w,"Hall of Fame",gold,2);
    centred64(x,y+112,w,"Rebuild the Past.",white,1);

    int cy=y+130;

    rr(x+20,cy,w-40,150,12,RGB(30,29,33));
    rr(x+20,cy,4,150,2,gold);

    colour_text64(x+36,cy+12,
                  "18 DECEMBER 2026",gold,1);

    colour_text64(x+36,cy+36,
                  "The Multimedia Breakthrough",white,1);

    colour_text64(x+36,cy+64,
                  "Native NVIDIA HDMI audio",white,1);

    colour_text64(x+36,cy+88,
                  "First complete Rickroll playback",white,1);

    colour_text64(x+36,cy+112,
                  "USB keyboard and mouse restored",white,1);

    centred64(x,y+h-30,w,
              "History is still being written.",gold,1);
}





static int dark64=0;
static int accent64=1;
static int javascript64=1;
static int cookies64=1;
static int images64=1;

static unsigned int accent_colour64(void)
{
    unsigned int colours[]={
        RGB(215,10,83),
        RGB(0,122,255),
        RGB(52,199,89),
        RGB(175,82,222)
    };
    return colours[accent64];
}

static int settings_hit64(int x,int y,int w,int h)
{
    return mx64>=x && mx64<x+w &&
           my64>=y && my64<y+h;
}

static void settings_toggle64(
    int x,int y,int w,
    const char *name,
    const char *description,
    int enabled)
{
    unsigned int ink=dark64?
        RGB(245,245,250):RGB(30,33,40);
    unsigned int muted=dark64?
        RGB(165,170,185):RGB(105,110,125);

    colour_text64(x,y,name,ink,1);
    colour_text64(x,y+20,description,muted,1);

    rr(x+w-48,y+5,44,24,12,
       enabled?accent_colour64():RGB(130,135,145));

    rr(x+w-45+(enabled?20:0),y+8,
       18,18,9,RGB(255,255,255));
}


static void settings_window64(void)
{
    int w=window_width64();
    int h=window_height64();
    

    int x=window_left64();
    int y=window_top64();
    int cx=x+168;
    int cw=w-180;

    unsigned int bg=dark64?
        RGB(23,25,31):RGB(239,241,245);
    unsigned int side=dark64?
        RGB(34,37,46):RGB(224,227,233);
    unsigned int panel=dark64?
        RGB(39,42,51):RGB(255,255,255);
    unsigned int ink=dark64?
        RGB(242,244,249):RGB(30,33,40);
    unsigned int muted=dark64?
        RGB(158,164,178):RGB(112,117,128);

    const char *pages[]={
        "General","Appearance","Browser",
        "Network","Privacy","Display",
        "Sound","Input","Cryptography","Power"
    };

    rr(x,y,w,h,12,bg);



    rr(x+12,y+52,144,h-64,10,side);

    int step=(h-76)/10;
    if(step>38)step=38;

    for(int i=0;i<10;i++){
        int yy=y+58+i*step;
        if(i==settings_page64)
            rr(x+18,yy,132,step-3,7,
               accent_colour64());

        colour_text64(x+24,yy+5,pages[i],
            i==settings_page64?
            RGB(255,255,255):ink,1);
    }

    colour_text64(cx+12,y+58,
                  pages[settings_page64],ink,2);

    rr(cx,y+96,cw,h-108,12,panel);

    int tx=cx+14;
    int ty=y+110;

    if(settings_page64==0){
        colour_text64(tx,ty,"Aevum OS",ink,2);
        colour_text64(tx,ty+38,
                      "Etna v0.9",muted,1);
        colour_text64(tx,ty+60,
                      "Native x86-64 kernel",ink,1);
        colour_text64(tx,ty+84,
                      "Processor:",muted,1);
        clipped_text64(tx,ty+104,
                       cpu_name64,(cw-28)/9);

        char ram[32];
        number64(ram_mib64,ram);
        colour_text64(tx,ty+128,
                      "Boot available RAM (MiB)",ink,1);
        colour_text64(tx,ty+148,ram,ink,1);

        settings_toggle64(tx,ty+180,cw-28,
            "Reduce motion","Transition preference",
            motion64);
    }
    else if(settings_page64==1){
        colour_text64(tx,ty,"Appearance",ink,1);

        int bw=(cw-38)/2;
        rr(tx,ty+28,bw,34,8,
           !dark64?accent_colour64():side);
        rr(tx+bw+10,ty+28,bw,34,8,
           dark64?accent_colour64():side);

        colour_text64(tx+12,ty+37,"Light",
            !dark64?RGB(255,255,255):ink,1);
        colour_text64(tx+bw+22,ty+37,"Dark",
            dark64?RGB(255,255,255):ink,1);

        colour_text64(tx,ty+84,
                      "Accent colour",ink,1);

        unsigned int colours[]={
            RGB(215,10,83),RGB(0,122,255),
            RGB(52,199,89),RGB(175,82,222)
        };

        for(int i=0;i<4;i++){
            int xx=tx+i*48;
            rr(xx,ty+112,32,32,16,colours[i]);
            if(accent64==i)
                ol(xx-3,ty+109,38,38,ink);
        }

        settings_toggle64(tx,ty+166,cw-28,
            "Reduce motion","Transition preference",
            motion64);
    }
    else if(settings_page64==2){
        settings_toggle64(tx,ty,cw-28,
            "JavaScript","Allow website scripts",
            javascript64);
        settings_toggle64(tx,ty+54,cw-28,
            "Website cookies","Remember sessions",
            cookies64);
        settings_toggle64(tx,ty+108,cw-28,
            "Load images","Website image preference",
            images64);
        colour_text64(tx,ty+168,
            "Compatibility engine: unavailable",muted,1);
        colour_text64(tx,ty+194,
            "Browser engine port pending",muted,1);
    }
    else if(settings_page64==3){
        colour_text64(tx,ty,
                      "Connection: unavailable",ink,1);
        colour_text64(tx,ty+34,
                      ethernet_driver64(),muted,1);
        colour_text64(tx,ty+62,
                      "Wi-Fi driver unavailable",muted,1);
        colour_text64(tx,ty+90,
                      "DHCP and DNS: unavailable",muted,1);
        colour_text64(tx,ty+118,
                      "HTTPS: not yet available",muted,1);
    }
    else if(settings_page64==4){
        settings_toggle64(tx,ty,cw-28,
            "Website cookies","Native browser preference",
            cookies64);
        colour_text64(tx,ty+66,
                      "Usage reporting: OFF",ink,1);
        colour_text64(tx,ty+100,
                      "No background analytics",muted,1);
    }
    else if(settings_page64==5){
        char value[32];
        colour_text64(tx,ty,"Framebuffer width",ink,1);
        number64(screen->width,value);
        colour_text64(tx,ty+22,value,muted,1);

        colour_text64(tx,ty+58,"Framebuffer height",ink,1);
        number64(screen->height,value);
        colour_text64(tx,ty+80,value,muted,1);

        colour_text64(tx,ty+120,
                      "Resolution switching: pending",muted,1);
    }
    else if(settings_page64==6){
        colour_text64(tx,ty,"Audio output",ink,1);
        colour_text64(tx,ty+32,
                      "Native HDA port pending",muted,1);
        colour_text64(tx,ty+64,
                      "Volume and mute unavailable",muted,1);
    }
    else if(settings_page64==7){
        colour_text64(tx,ty,"Keyboard: PS/2",ink,1);
        colour_text64(tx,ty+32,"Mouse: PS/2",ink,1);
        colour_text64(tx,ty+64,
                      "USB input port pending",muted,1);
        colour_text64(tx,ty+96,
                      "Layout: US",muted,1);
    }
    else if(settings_page64==8){
        colour_text64(tx,ty,
                      "Post-quantum cryptography",ink,1);
        colour_text64(tx,ty+36,
                      "ML-KEM: not installed",muted,1);
        colour_text64(tx,ty+64,
                      "ML-DSA: not installed",muted,1);
        colour_text64(tx,ty+92,
                      "SLH-DSA: not installed",muted,1);
    }
    else{
        colour_text64(tx,ty,
                      "Power management",ink,1);
        colour_text64(tx,ty+36,
                      "Shutdown: pending",muted,1);
        colour_text64(tx,ty+64,
                      "Restart: pending",muted,1);
        colour_text64(tx,ty+92,
                      "Sleep: pending",muted,1);
    }
}

static void settings_controls64(void)
{
    int w=window_width64();
    int h=window_height64();
    

    int x=window_left64();
    int y=window_top64();
    int cw=w-180;
    int tx=x+182;
    int ty=y+110;
    int step=(h-76)/10;
    if(step>38)step=38;

    for(int i=0;i<10;i++){
        if(settings_hit64(x+18,y+58+i*step,
                          132,step-3)){
            settings_page64=i;
            return;
        }
    }

    if(settings_page64==0){
        if(settings_hit64(tx,ty+180,cw-28,42))
            motion64=!motion64;
    }
    else if(settings_page64==1){
        int bw=(cw-38)/2;

        if(settings_hit64(tx,ty+28,bw,34))
            dark64=0;
        if(settings_hit64(tx+bw+10,ty+28,bw,34))
            dark64=1;

        for(int i=0;i<4;i++)
            if(settings_hit64(tx+i*48,ty+112,32,32))
                accent64=i;

        if(settings_hit64(tx,ty+166,cw-28,42))
            motion64=!motion64;
    }
    else if(settings_page64==2){
        if(settings_hit64(tx,ty,cw-28,44))
            javascript64=!javascript64;
        if(settings_hit64(tx,ty+54,cw-28,44))
            cookies64=!cookies64;
        if(settings_hit64(tx,ty+108,cw-28,44))
            images64=!images64;
    }
    else if(settings_page64==4){
        if(settings_hit64(tx,ty,cw-28,44))
            cookies64=!cookies64;
    }
}




static char nano64[8192];
static int nano_len64,nano_cursor64;
static int nano_scroll64;
static int nano_modified64;

static char address64[256];
static int address_len64;

static char message64[512];
static int message_len64;

static int browser_requested64;

static int browser_busy64;
static char browser_status64[128]="Enter a website address.";
static char browser_page64[65536];
static int browser_scroll64;
static void browser_service64(void);


static unsigned char browser_style64[65536];


#define BROWSER_MAX_LINKS64 1024

static unsigned short browser_link64[65536];
static char browser_href64[BROWSER_MAX_LINKS64][256];
static unsigned int browser_links64;

static int browser_page_x64;
static int browser_page_y64;
static int browser_page_w64;
static int browser_page_h64;

static char browser_base64[256];

static int browser_prefix64(const char *s,const char *p){
    while(*p){
        if(*s++!=*p++)return 0;
    }
    return 1;
}


#define FORM_FIELD64 65534
#define FORM_SUBMIT64 65535

static char form_action64[256];
static char form_name64[64];
static char form_value64[128];
static int form_focus64;
static int form_ready64;

static int browser_submit_form64(void);

static int browser_open_link64(unsigned int id){
    if(!id || id>browser_links64 || browser_busy64)
        return 0;

    const char *href=browser_href64[id-1];
    const char *base=browser_base64;

    char url[256];
    unsigned int n=0,start=0;

    if(!href[0] || href[0]=='#')return 0;

    if(browser_prefix64(href,"https://") ||
       browser_prefix64(href,"http://")){
        n=0;
    }else{
        unsigned int scheme=0;

        while(base[scheme] && base[scheme]!=':')
            scheme++;

        if(base[scheme]!=':' ||
           base[scheme+1]!='/' ||
           base[scheme+2]!='/')return 0;

        unsigned int host=scheme+3;

        while(base[host] && base[host]!='/' &&
              base[host]!='?' && base[host]!='#')
            host++;

        if(href[0]=='/' && href[1]=='/'){
            n=scheme+1;
        }else if(href[0]=='/'){
            n=host;
        }else{
            for(unsigned int i=0;href[i] &&
                href[i]!='/' && href[i]!='?' &&
                href[i]!='#';i++)
                if(href[i]==':')return 0;

            unsigned int end=host;

            while(base[end] && base[end]!='?' &&
                  base[end]!='#')end++;

            if(href[0]=='?'){
                n=end;
            }else{
                n=host;

                for(unsigned int i=host;i<end;i++)
                    if(base[i]=='/')n=i+1;
            }
        }

        for(unsigned int i=0;i<n;i++)
            url[i]=base[i];

        if(n==host && href[0]!='/'){
            if(n>=255)return 0;
            url[n++]='/';
        }
    }

    while(href[start] && href[start]!='#'){
        unsigned char c=href[start++];

        if(c<=32 || c>=127 || n>=255)return 0;

        url[n++]=c;
    }

    url[n]=0;

    for(unsigned int i=0;i<=n;i++)
        address64[i]=url[i];

    address_len64=n;
    browser_requested64=1;

    return 1;
}


static int browser_submit_form64(void){
    if(!form_ready64 || browser_busy64 ||
       browser_links64>=BROWSER_MAX_LINKS64)
        return 0;

    char url[256];
    unsigned int n=0;
    const char *action=form_action64;

    if(!action[0])action=browser_base64;

    while(*action && *action!='?' &&
          *action!='#' && n<255)
        url[n++]=*action++;

    if(n>=254)return 0;
    url[n++]='?';

    const char *parts[]={form_name64,form_value64};
    const char hex[]="0123456789ABCDEF";

    for(int part=0;part<2;part++){
        if(part){
            if(n>=255)return 0;
            url[n++]='=';
        }

        for(const char *q=parts[part];*q;q++){
            unsigned char c=*q;

            if(n>=252)return 0;

            if((c>='a'&&c<='z') ||
               (c>='A'&&c<='Z') ||
               (c>='0'&&c<='9') ||
               c=='-'||c=='_'||c=='.'){
                url[n++]=c;
            }else if(c==' '){
                url[n++]='+';
            }else{
                url[n++]='%';
                url[n++]=hex[c>>4];
                url[n++]=hex[c&15];
            }
        }
    }

    url[n]=0;

    unsigned int id=browser_links64++;
    for(unsigned int i=0;i<=n;i++)
        browser_href64[id][i]=url[i];

    form_focus64=0;
    return browser_open_link64(id+1);
}

static int browser_click_link64(int x,int y){
    if(browser_busy64)return 0;

    int px=x-browser_page_x64-18;
    int py=y-browser_page_y64-10;

    int cols=(browser_page_w64-36)/9;
    int rows=(browser_page_h64-20)/18;

    if(cols>250)cols=250;

    if(cols<8 || px<0 || py<0 ||
       px>=cols*9 || py>=rows*18)return 0;

    int wanted_col=px/9;
    int wanted_row=py/18+browser_scroll64;

    int col=0,row=0;

    for(unsigned int i=0;
        i<sizeof(browser_page64)&&browser_page64[i];i++){

        if(browser_page64[i]=='\n'){
            row++;
            col=0;
            continue;
        }

        if(col>=cols){
            row++;
            col=0;
        }

        if(row==wanted_row && col==wanted_col)
            {
                unsigned int id=browser_link64[i];

                if(id==FORM_FIELD64){
                    form_focus64=1;
                    return 1;
                }

                if(id==FORM_SUBMIT64)
                    return browser_submit_form64();

                form_focus64=0;
                return browser_open_link64(id);
            }

        if(row>wanted_row)return 0;

        col++;
    }

    return 0;
}


static unsigned int browser_fg64[65536];
static unsigned int browser_bg64[65536];

static void browser_draw_page64(int x,int y,int w,int h){
    browser_page_x64=x;
    browser_page_y64=y;
    browser_page_w64=w;
    browser_page_h64=h;

    int cols=(w-36)/9;
    if(cols<8)return;
    if(cols>250)cols=250;

    int col=0,row=0;
    int maxrows=(h-20)/18;

    for(unsigned int i=0;
        i<sizeof(browser_page64)&&browser_page64[i];i++){

        unsigned char c=browser_page64[i];

        if(c=='\n'){
            row++;
            col=0;
            continue;
        }

        if(col>=cols){
            row++;
            col=0;
        }

        int visible=row-browser_scroll64;

        if(visible>=maxrows)return;

        if(visible>=0&&c>=32&&c<127){

            unsigned int colour=RGB(30,35,45);

            switch(browser_style64[i]){
                case 1: colour=RGB(10,15,25);break;
                case 2: colour=RGB(20,90,210);break;
                case 3: colour=RGB(0,0,0);break;
            }

            
            if(browser_fg64[i]!=0xffffffffu)
                colour=browser_fg64[i];

            if(browser_bg64[i]!=0xffffffffu)
                rr(x+18+col*9,
                   y+10+visible*18,
                   9,18,0,browser_bg64[i]);


            if(browser_link64[i]==FORM_FIELD64){
                unsigned int offset=0;
                unsigned int k=i;

                while(k &&
                      browser_link64[k-1]==FORM_FIELD64){
                    k--;
                    offset++;
                }

                unsigned int length=0;
                while(form_value64[length])length++;

                rr(x+18+col*9,y+10+visible*18,
                   9,18,0,RGB(255,255,255));

                c=offset<length?
                    form_value64[offset]:' ';

                colour=RGB(20,25,32);

                if(form_focus64 && offset==length)
                    c='|';
            }

            if(browser_link64[i]==FORM_SUBMIT64){
                rr(x+18+col*9,y+10+visible*18,
                   9,18,0,RGB(35,105,220));
                colour=RGB(255,255,255);
            }

            char glyph[2]={(char)c,0};

            colour_text64(
                x+18+col*9,
                y+10+visible*18,
                glyph,colour,1);

            if(browser_link64[i] && browser_link64[i]<FORM_FIELD64){
                colour_text64(
                    x+18+col*9,
                    y+13+visible*18,
                    "_",colour,1);
            }

        }

        col++;
    }
}


static int editor_notice64;

static int app_width64(void){return window_width64();}

static int app_left64(void){return window_left64();}

static void app_frame64(const char *title)
{
    int wy=window_top64()-48;
    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    rr(x,(48)+wy,w,h,12,RGB(23,26,34));
    rr(x,(48)+wy,w,34,10,RGB(42,48,60));



}

static void files_window64(void)
{
    int wy=window_top64()-48;
    app_frame64("Files");

    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    rr(x+12,(94)+wy,130,h-58,9,RGB(35,40,51));

    text64(x+24,(110)+wy,"Locations");
    text64(x+24,(148)+wy,"Home");
    text64(x+24,(182)+wy,"Devices");

    rr(x+154,(94)+wy,w-166,h-58,9,
       RGB(29,33,43));

    colour_text64(x+170,(112)+wy,
                  "Storage",RGB(185,201,237),2);

    text64(x+170,(162)+wy,"No mounted volumes");
    text64(x+170,(190)+wy,"NVMe and FAT32 port pending.");
}

static void browser_window64(void)
{
    int wy=window_top64()-48;
    app_frame64("Browser");

    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    rr(x+12,(94)+wy,w-72,34,8,RGB(240,242,247));
    rr(x+w-52,(94)+wy,40,34,8,accent_colour64());

    text64(x+w-39,(103)+wy,">");

    int cols=(w-94)/9;
    int start=address_len64>cols?
              address_len64-cols:0;

    colour_text64(x+22,(103)+wy,address64+start,
                  RGB(20,25,32),1);

    rr(x+12,(140)+wy,w-24,h-104,10,
       RGB(240,242,247));


    colour_text64(x+24,144+wy,
                  browser_status64,
                  RGB(65,75,90),1);

    if(browser_page64[0])
        browser_draw_page64(
            x+12,168+wy,w-24,h-132);

}

static void yipyap_window64(void)
{
    int wy=window_top64()-48;
    app_frame64("YipYap");

    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    rr(x+12,(94)+wy,130,h-58,9,RGB(35,40,51));

    text64(x+24,(110)+wy,"Messages");
    text64(x+24,(148)+wy,"Offline");

    rr(x+154,(94)+wy,w-166,h-116,9,
       RGB(29,33,43));

    text64(x+170,(116)+wy,"No active conversations");
    text64(x+170,(144)+wy,"Messaging service unavailable");

    rr(x+154,(48+h-56)+wy,w-166,40,8,
       RGB(48,54,66));

    int cols=(w-190)/9;
    int start=message_len64>cols?
              message_len64-cols:0;

    clipped_text64(x+166,(48+h-44)+wy,
                   message64+start,cols);
}


static void playback_window64(void)
{
    int wy=window_top64()-48;
    app_frame64("Playback Viewer");

    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    int vx=x+12;
    int vy=94+wy;
    int vw=w-24;
    int vh=h-140;

    if(vw<1 || vh<1)return;

    fr(vx,vy,vw,vh,RGB(0,0,0));

    unsigned int fw,fh;

    const unsigned int *frame=
        media_pixels64(&fw,&fh);

    if(frame && fw && fh){
        int dw=vw;
        int dh=(unsigned int)dw*fh/fw;

        if(dh>vh){
            dh=vh;
            dw=(unsigned int)dh*fw/fh;
        }

        int ox=vx+(vw-dw)/2;
        int oy=vy+(vh-dh)/2;

        for(int j=0;j<dh;j++){
            unsigned int sy=(unsigned int)j*fh/dh;

            for(int i=0;i<dw;i++){
                unsigned int sx=(unsigned int)i*fw/dw;
                unsigned int c=frame[sy*fw+sx];

                pixel64(ox+i,oy+j,
                    (c>>16)&255,
                    (c>>8)&255,
                    c&255);
            }
        }
    }else{
        centred64(vx,vy+vh/2,vw,
            playback_busy64
                ?"Loading media..."
                :"Aevum Playback Viewer",
            RGB(220,225,235),1);
    }

    int y=48+h-76+wy;

    fr(x+24,y,w-48,4,RGB(80,85,95));

    unsigned int elapsed=playback_elapsed64;

    if(elapsed>197397)elapsed=197397;

    int progress=(unsigned long long)
        (w-48)*elapsed/197397;

    fr(x+24,y,progress,4,RGB(110,170,255));

    char clock[6];
    playback_time_text64(clock,elapsed);

    text64(x+24,y+15,clock);
    text64(x+w-70,y+15,"03:17");

    rr(x+w/2-45,y+9,90,30,7,
       RGB(65,100,155));

    centred64(x+w/2-45,y+16,90,
        playback_busy64?"Stop":"Play",
        RGB(255,255,255),1);

    text64(x+24,48+h-20+wy,
           playback_status64);
}

static void nano_window64(void)
{
    int wy=window_top64()-48;
    app_frame64("Nano - Untitled");

    int x=app_left64();
    int w=app_width64();
    int h=window_height64();

    fr(x+10,(94)+wy,w-20,h-106,RGB(0,0,0));

    int cols=(w-40)/9;
    int rows=(h-126)/18;
    int row=0,col=0;
    int cursor_row=0;

    for(int i=0;i<nano_cursor64;i++){
        if(nano64[i]=='\n'){
            row++;
            col=0;
        }else if(++col>=cols){
            row++;
            col=0;
        }
    }

    cursor_row=row;

    if(cursor_row<nano_scroll64)
        nano_scroll64=cursor_row;

    if(cursor_row>=nano_scroll64+rows)
        nano_scroll64=cursor_row-rows+1;

    row=0;
    col=0;

    for(int i=0;i<=nano_len64;i++){
        int visible=row>=nano_scroll64 &&
                    row<nano_scroll64+rows;

        int px=x+20+col*9;
        int py=98+(row-nano_scroll64)*18;

        if(i==nano_cursor64 && visible)
            fr(px,(py)+wy,2,16,RGB(100,255,140));

        if(i==nano_len64)break;

        if(nano64[i]=='\n'){
            row++;
            col=0;
            continue;
        }

        if(visible){
            char c[2]={nano64[i],0};
            text64(px,(py)+wy,c);
        }

        if(++col>=cols){
            row++;
            col=0;
        }
    }

    int sy=48+h-30;

    fr(x+10,(sy)+wy,w-20,24,RGB(42,48,60));

    text64(x+18,(sy+4)+wy,
        editor_notice64?
        "Save unavailable - RAM only":
        nano_modified64?
        "Modified | Ctrl+S Save | Esc Close":
        "Ctrl+S Save | Esc Close");
}

static char app_character64(unsigned char sc)
{
    static const char normal[128]={
        [2]='1',[3]='2',[4]='3',[5]='4',
        [6]='5',[7]='6',[8]='7',[9]='8',
        [10]='9',[11]='0',[12]='-',[13]='=',
        [16]='q',[17]='w',[18]='e',[19]='r',
        [20]='t',[21]='y',[22]='u',[23]='i',
        [24]='o',[25]='p',[26]='[',[27]=']',
        [30]='a',[31]='s',[32]='d',[33]='f',
        [34]='g',[35]='h',[36]='j',[37]='k',
        [38]='l',[39]=';',[40]='\'',[41]='`',
        [43]='\\',[44]='z',[45]='x',[46]='c',
        [47]='v',[48]='b',[49]='n',[50]='m',
        [51]=',',[52]='.',[53]='/',[57]=' '
    };

    static const char shifted[128]={
        [2]='!',[3]='@',[4]='#',[5]='$',
        [6]='%',[7]='^',[8]='&',[9]='*',
        [10]='(',[11]=')',[12]='_',[13]='+',
        [26]='{',[27]='}',[39]=':',[40]='"',
        [41]='~',[43]='|',[51]='<',[52]='>',
        [53]='?'
    };

    if(sc>=128)return 0;

    char c=normal[sc];

    if(shift64){
        if(shifted[sc])return shifted[sc];
        if(c>='a' && c<='z')c-=32;
    }

    return c;
}

static void nano_insert64(char c)
{
    if(nano_len64>=8191)return;

    for(int i=nano_len64;i>=nano_cursor64;i--)
        nano64[i+1]=nano64[i];

    nano64[nano_cursor64++]=c;
    nano_len64++;
    nano_modified64=1;
    editor_notice64=0;
}

static void other_app_key64(unsigned char sc)
{
    static int extended=0;

    if(sc==0xe0){extended=1;return;}

    int ext=extended;
    extended=0;

    if(sc==0x2a||sc==0x36){shift64=1;return;}
    if(sc==0xaa||sc==0xb6){shift64=0;return;}
    if(sc==0x1d){ctrl64=1;return;}
    if(sc==0x9d){ctrl64=0;return;}
    if(sc&128)return;

    if(sc==1){
        close_window64(app64);
        return;
    }

    if(app64==7){
        if(sc==0x39 || sc==0x1c)
            playback_toggle64();
        return;
    }




    if(app64==3 && sc==0x0f &&
       form_ready64 && form_name64[0] &&
       !browser_busy64){
        form_focus64=!form_focus64;
        return;
    }

    if(app64==3 && form_focus64){
        if(browser_busy64)return;

        unsigned int n=0;
        while(form_value64[n])n++;

        if(sc==0x1c){
            browser_submit_form64();
            return;
        }

        if(sc==0x0f){
            form_focus64=0;
            return;
        }

        if(sc==0x0e){
            if(n)form_value64[n-1]=0;
            return;
        }

        if(ctrl64 && sc==0x1e){
            form_value64[0]=0;
            return;
        }

        if(ctrl64 || ext)return;

        char c=app_character64(sc);

        if(c && n<sizeof(form_value64)-1){
            form_value64[n]=c;
            form_value64[n+1]=0;
        }

        return;
    }

    if(app64==6){
        if(ctrl64 && sc==0x1f){
            editor_notice64=1;
            return;
        }

        if(ctrl64)return;

        if(ext && sc==0x4b){
            if(nano_cursor64>0)nano_cursor64--;
            return;
        }

        if(ext && sc==0x4d){
            if(nano_cursor64<nano_len64)
                nano_cursor64++;
            return;
        }

        if(ext && (sc==0x48||sc==0x50)){
            int start=nano_cursor64;

            while(start>0 &&
                  nano64[start-1]!='\n')start--;

            int column=nano_cursor64-start;

            if(sc==0x48 && start>0){
                int end=start-1;
                start=end;

                while(start>0 &&
                      nano64[start-1]!='\n')start--;

                nano_cursor64=start+column;
                if(nano_cursor64>end)
                    nano_cursor64=end;
            }
            else if(sc==0x50){
                int end=nano_cursor64;

                while(end<nano_len64 &&
                      nano64[end]!='\n')end++;

                if(end<nano_len64){
                    start=end+1;
                    end=start;

                    while(end<nano_len64 &&
                          nano64[end]!='\n')end++;

                    nano_cursor64=start+column;
                    if(nano_cursor64>end)
                        nano_cursor64=end;
                }
            }

            return;
        }

        if(sc==0x0e && nano_cursor64>0){
            nano_cursor64--;

            for(int i=nano_cursor64;i<nano_len64;i++)
                nano64[i]=nano64[i+1];

            nano_len64--;
            nano_modified64=1;
            return;
        }

        if(ext && sc==0x53){
            if(nano_cursor64<nano_len64){
                for(int i=nano_cursor64;i<nano_len64;i++)
                    nano64[i]=nano64[i+1];

                nano_len64--;
                nano_modified64=1;
            }
            return;
        }

        if(sc==0x1c){
            nano_insert64('\n');
            return;
        }

        if(sc==0x0f){
            for(int i=0;i<4;i++)nano_insert64(' ');
            return;
        }

        if(ext)return;

        char c=app_character64(sc);
        if(c)nano_insert64(c);
    }
    else if(app64==3 || app64==4){
        char *buffer=app64==3?address64:message64;

        int *len=app64==3?
                 &address_len64:&message_len64;

        int limit=app64==3?255:511;

        if(sc==0x0e && *len>0){
            buffer[--(*len)]=0;
            return;
        }

        if(sc==0x1c){
            if(app64==3&&!browser_busy64)browser_requested64=1;
            return;
        }

        if(ext||ctrl64)return;

        char c=app_character64(sc);

        if(c && *len<limit){
            buffer[(*len)++]=c;
            buffer[*len]=0;
        }
    }
}


static void draw_window64(int id)
{
    window64 *v=&windows64[id];

    drawing64=id;

    clip_enabled64=1;
    clip_x64=v->x;
    clip_y64=v->y;
    clip_w64=v->w;
    clip_h64=v->h;

    switch(id){
        case 0:terminal_window64();break;
        case 1:files_window64();break;
        case 2:settings_window64();break;
        case 3:browser_window64();break;
        case 4:yipyap_window64();break;
        case 5:hall_window64();break;
        case 6:nano_window64();break;
        case 7:playback_window64();break;
    }


    unsigned int border=id==app64?
        RGB(145,170,220):RGB(75,80,95);

    ol(v->x,v->y,v->w,v->h,border);

    int x=v->x;
    int y=v->y;

    rr(x+1,y+1,v->w-2,29,9,
       id==app64?RGB(48,54,66):RGB(38,42,51));

    unsigned int colours[3]={
        RGB(255,95,87),
        RGB(254,188,46),
        RGB(40,200,64)
    };

    for(int i=0;i<3;i++){
        unsigned int c=colours[i];

        if(id!=app64)
            c=RGB(((c>>16)&255)*65/100,
                  ((c>>8)&255)*65/100,
                  (c&255)*65/100);

        rr(x+12+i*22,y+8,14,14,7,c);
    }

    const char *titles[]={
        "Terminal","Files","System Settings",
        "Browser","YipYap","Hall of Fame",
        "Nano - Untitled","Playback Viewer"
    };

    int n=0;
    while(titles[id][n])n++;

    text64(x+v->w-14-n*9,y+7,titles[id]);

    clip_enabled64=0;
    drawing64=-1;
}


static int interpolate64(int from,int to,int t)
{
    return from+(to-from)*t/1024;
}

static void animated_window64(void)
{
    transition64 *q=&animation64;

    unsigned long long elapsed=now_ms64()-q->start;

    int t=elapsed>=(unsigned int)q->duration?
          1024:(int)(elapsed*1024/q->duration);

    /* Smoothstep easing */
    t=t*t*(3072-2*t)/(1024*1024);

    int x=interpolate64(q->sx,q->ex,t);
    int y=interpolate64(q->sy,q->ey,t);
    int w=interpolate64(q->sw,q->ew,t);
    int h=interpolate64(q->sh,q->eh,t);

    if(w<1 || h<1)return;

    int id=q->id;
    window64 actual=windows64[id];
    window64 src=q->source;

    windows64[id]=src;
    target64=surface64;

    fr(src.x,src.y,src.w,src.h,RGB(23,26,34));
    draw_window64(id);

    windows64[id]=actual;
    target64=back64;

    int stride=screen->width;

    for(int j=0;j<h;j++){
        int dy=y+j;
        if(dy<24 || dy>=(int)screen->height-64)
            continue;

        int sy=src.y+j*src.h/h;

        for(int i=0;i<w;i++){
            int dx=x+i;
            if(dx<0 || dx>=stride)continue;

            int sx=src.x+i*src.w/w;

            back64[dy*stride+dx]=
                surface64[sy*stride+sx];
        }
    }
}

static void scene64(void)
{

    int w=screen->width,h=screen->height;

    if(animation64.active &&
       (motion64 || now_ms64()-animation64.start>=
        (unsigned int)animation64.duration))
        animation64.active=0;

    if(buffered64)target64=back64;

    for(int y=0;y<h;y++)
        for(int x=0;x<w;x++){
            unsigned int r,g,b;
            wallpaper_pixel(x,y,&r,&g,&b);
            pixel64(x,y,r,g,b);
        }

    unsigned int last=0;

    for(int pass=0;pass<8;pass++){
        int id=-1;

        for(int i=0;i<8;i++){
            window64 *v=&windows64[i];


            if(!v->opened || v->minimised ||
               v->order<=last)continue;

            if(animation64.active &&
               animation64.id==i)continue;

            if(id<0 || v->order<windows64[id].order)
                id=i;
        }

        if(id<0)break;

        draw_window64(id);
        last=windows64[id].order;
    }


    if(animation64.active)
        animated_window64();

    for(int i=0;i<8;i++)
        running64[i]=windows64[i].opened;

    topbar64();
    dock_refresh64();
    panel_draw64();

    if(menu64>=0){
        rr(menu_x64,menu_y64,180,140,10,
           RGB(40,45,58));

        text64(menu_x64+12,menu_y64+10,"Minimise");
        text64(menu_x64+12,menu_y64+44,
            windows64[menu64].maximised?
            "Restore":"Maximise");
        text64(menu_x64+12,menu_y64+78,"Close");

        text64(menu_x64+12,menu_y64+112,"Cancel");
    }

    target64=0;
    present64();
}


static void click64(void)
{
    int pw=screen->width;
    int px=pw-332;

    if(my64<24){
        int next=0;

        if(mx64>=pw-30)next=4;
        else if(mx64>=pw-88)next=3;
        else if(mx64>=pw-125)next=1;
        else if(mx64>=pw-165)next=2;

        panel64=(panel64==next)?0:next;
        scene64();
        return;
    }

    if(panel64){
        if(panel_hit64(px,32,320,270)){
            if(panel64==1 &&
               panel_hit64(px+12,260,296,34)){
                panel64=0;
                open_window64(2);
                settings_page64=3;
            }
            else if(panel64==2 &&
                    panel_hit64(px+12,260,296,34)){
                panel64=0;
                open_window64(2);
                settings_page64=6;
            }
            else if(panel64==4 &&
                    panel_hit64(px+12,200,296,34)){
                panel64=5;
            }
            else if(panel64==5){
                if(panel_hit64(px+12,152,296,34)){
                    panel64=4;
                }
                else if(panel_hit64(px+12,200,296,34)){
                    for(unsigned int n=0;n<100000;n++){
                        if(!(input_in64(0x64)&2)){
                            input_out64(0x64,0xfe);
                            break;
                        }
                    }
                    for(volatile unsigned int n=0;
                        n<10000000;n++)
                        __asm__ volatile("pause");

                    outb(0xB2,0xBE);

                    for(unsigned int wait=0;
                        wait<1000000u;wait++){
                        __asm__ volatile("pause");
                    }

                    panel64=6;
                }
            }
            else if(panel64==6 &&
                    panel_hit64(px+12,200,296,34)){
                panel64=0;
            }

            scene64();
            return;
        }

        panel64=0;
        scene64();
        return;
    }


    if(menu64>=0){
        int id=menu64;
        menu64=-1;

        if(panel_hit64(menu_x64,menu_y64,180,140)){
            int row=(my64-menu_y64)/34;

            if(row==0)minimise_window64(id);
            else if(row==1)maximise_window64(id);
            else if(row==2)close_window64(id);
        }

        scene64();
        return;
    }

    int w=screen->width,h=screen->height;
    int count=dock_count64();
    int step=dock_step64(w);
    int x=mx64-(w-count*step)/2;

    if(my64>=h-64 && x>=0 && x<count*step){
        open_window64(dock_app64(x/step));
        scene64();
        return;
    }

    int id=-1;

    for(int i=0;i<8;i++){
        window64 *v=&windows64[i];

        if(v->opened && !v->minimised &&
           panel_hit64(v->x,v->y,v->w,v->h)){
            if(id<0 || v->order>windows64[id].order)
                id=i;
        }
    }

    if(id<0)return;

    focus_window64(id);

    window64 *v=&windows64[id];
    int lx=mx64-v->x;
    int ly=my64-v->y;


    if(ly>=4 && ly<26 && lx>=8 && lx<74){
        int button=(lx-8)/22;

        last_title64=-1;

        if(button==0)close_window64(id);
        else if(button==1)minimise_window64(id);
        else if(button==2)maximise_window64(id);

        scene64();
        return;
    }

    if(ly>=7 && ly<30){
        unsigned long long now=now_ms64();

        int dx=mx64-last_click_x64;
        int dy=my64-last_click_y64;

        if(ticks_ms64 && last_title64==id &&
           now-last_click64<350 &&
           dx*dx+dy*dy<64){
            last_title64=-1;
            maximise_window64(id);
            scene64();
            return;
        }

        last_title64=id;
        last_click64=now;
        last_click_x64=mx64;
        last_click_y64=my64;
    }else last_title64=-1;


    int edges=0;

    if(!v->maximised){
        if(lx<7)edges|=1;
        if(lx>=v->w-7)edges|=2;
        if(ly<7)edges|=4;
        if(ly>=v->h-7)edges|=8;
    }

    if(edges || (ly<30 && !v->maximised)){
        dragging64=id;
        drag_mode64=edges?edges:16;

        drag_x64=v->x;
        drag_y64=v->y;
        drag_w64=v->w;
        drag_h64=v->h;

        drag_mx64=mx64;
        drag_my64=my64;
    }
    else if(id==7){
        if(lx>=v->w/2-45 &&
           lx<v->w/2+45 &&
           ly>=v->h-67 &&
           ly<v->h-37)
            playback_toggle64();
    }
    else if(id==2){
        settings_controls64();
    }
    else if(id==3 &&
            panel_hit64(v->x+v->w-52,
                        v->y+46,40,34)){
        if(!browser_busy64)browser_requested64=1;
    }
    else if(id==3){
        if(ly>=46 && ly<80)
            form_focus64=0;
        else
            browser_click_link64(mx64,my64);
    }

    scene64();
}

static void right_click64(void)
{
    if(panel64 || my64<24 ||
       my64>=(int)screen->height-64)return;

    int id=-1;

    for(int i=0;i<8;i++){
        window64 *v=&windows64[i];

        if(v->opened && !v->minimised &&
           panel_hit64(v->x,v->y,v->w,v->h)){
            if(id<0 || v->order>windows64[id].order)
                id=i;
        }
    }

    if(id<0)return;

    if(my64>=windows64[id].y+30)return;

    focus_window64(id);

    menu64=id;
    menu_x64=clamp64(mx64,0,screen->width-180);
    menu_y64=clamp64(my64,24,screen->height-204);

    scene64();
}

static void move_window64(void)
{
    if(dragging64<0)return;

    window64 *v=&windows64[dragging64];

    int dx=mx64-drag_mx64;
    int dy=my64-drag_my64;
    int sw=screen->width;
    int bottom=screen->height-64;

    if(drag_mode64==16){
        v->x=clamp64(drag_x64+dx,0,sw-v->w);
        v->y=clamp64(drag_y64+dy,24,bottom-v->h);
    }else{
        int minw=min64(480,sw);
        int minh=min64(300,bottom-24);

        if(drag_mode64&1){
            v->x=clamp64(drag_x64+dx,0,
                         drag_x64+drag_w64-minw);
            v->w=drag_x64+drag_w64-v->x;
        }

        if(drag_mode64&2)
            v->w=clamp64(drag_w64+dx,minw,sw-v->x);

        if(drag_mode64&4){
            v->y=clamp64(drag_y64+dy,24,
                         drag_y64+drag_h64-minh);
            v->h=drag_y64+drag_h64-v->y;
        }

        if(drag_mode64&8)
            v->h=clamp64(drag_h64+dy,minh,bottom-v->y);
    }

    scene64();
}

#endif
