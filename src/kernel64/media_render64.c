typedef unsigned char u8;
typedef unsigned int u32;

#define VIDEO_W 720
#define VIDEO_H 480

static u32 pixels[VIDEO_W*VIDEO_H];

static unsigned int frame_width;
static unsigned int frame_height;
static unsigned int frame_number;

static int active;
static int cancelled;

extern unsigned int media_clock64(void);
extern void media_yield64(void);

static unsigned int clip(int value)
{
    if(value<0)return 0;
    if(value>255)return 255;
    return value;
}

void media_reset64(void)
{
    active=0;
    cancelled=0;
    frame_width=0;
    frame_height=0;
    frame_number=0;
}

void media_cancel64(void)
{
    cancelled=1;
}

int media_active64(void)
{
    return active;
}

unsigned int media_frame_number64(void)
{
    return frame_number;
}

void aevum_video_begin(void)
{
    active=1;
}

void aevum_video_finish(void)
{
    active=0;
}

int aevum_video_stop(void)
{
    media_yield64();
    return cancelled;
}

unsigned int aevum_video_time(void)
{
    return media_clock64();
}

void aevum_video_frame(
    const unsigned char *yuv,
    unsigned int w,
    unsigned int h)
{
    if(!yuv || !w || !h ||
       (w&1) || (h&1) ||
       w>1920 || h>1088)
        return;

    unsigned int tw=VIDEO_W;
    unsigned int aspect_w=w;
    unsigned int aspect_h=h;

    if(w==720 && h==480){
        aspect_w=16;
        aspect_h=9;
    }

    unsigned int th=tw*aspect_h/aspect_w;

    if(th>VIDEO_H){
        th=VIDEO_H;
        tw=th*aspect_w/aspect_h;
    }

    if(!tw || !th)return;

    const u8 *u=yuv+w*h;
    const u8 *v=u+w*h/4;

    unsigned int xmap[VIDEO_W];

    for(unsigned int x=0;x<tw;x++)
        xmap[x]=x*w/tw;

    for(unsigned int y=0;y<th;y++){
        unsigned int sy=y*h/th;

        for(unsigned int x=0;x<tw;x++){
            unsigned int sx=xmap[x];

            int Y=(int)yuv[sy*w+sx]-16;
            int U=(int)u[(sy/2)*(w/2)+sx/2]-128;
            int V=(int)v[(sy/2)*(w/2)+sx/2]-128;

            unsigned int r=clip(
                (298*Y+459*V+128)>>8);

            unsigned int g=clip(
                (298*Y-55*U-136*V+128)>>8);

            unsigned int b=clip(
                (298*Y+541*U+128)>>8);

            pixels[y*tw+x]=(r<<16)|(g<<8)|b;
        }
    }

    frame_width=tw;
    frame_height=th;
    frame_number++;

    media_yield64();
}

const unsigned int *media_pixels64(
    unsigned int *w,
    unsigned int *h)
{
    *w=frame_width;
    *h=frame_height;

    return frame_width && frame_height
        ? pixels : 0;
}
