extern void media_yield64(void);

#include <stdint.h>
#include <stdlib.h>
#include <string.h>


/* AEVUM_MEDIA_COMPAT */
#include <stddef.h>

static void *aevum_memchr(
    const void *ptr, int value, size_t count)
{
    const unsigned char *p = ptr;

    while (count--) {
        if (*p == (unsigned char)value)
            return (void *)p;
        p++;
    }

    return 0;
}

static char *aevum_strdup(const char *src)
{
    size_t n = 0;

    while (src[n])
        n++;

    char *dst = malloc(n + 1);

    if (!dst)
        return 0;

    for (size_t i = 0; i <= n; i++)
        dst[i] = src[i];

    return dst;
}

#define memchr aevum_memchr
#define strdup aevum_strdup

#define MINIMP4_IMPLEMENTATION

#define MINIMP4_ONLY_DEMUX 1
#include "minimp4.h"
#include "h264bsd_decoder.h"

extern unsigned int aevum_video_open(void);

extern int aevum_video_read(
    unsigned int offset, void *dst, unsigned int count);

extern void aevum_video_frame(
    const unsigned char *yuv,
    unsigned int width,
    unsigned int height);

extern unsigned int aevum_video_time(void);
extern int aevum_video_stop(void);
extern void aevum_video_begin(void);
extern void aevum_video_finish(void);

static int read_mp4(
    int64_t offset, void *buffer, size_t size, void *token)
{
    (void)token;

    if (offset < 0 || offset > 0xffffffffULL)
        return 1;

    return aevum_video_read(
        (unsigned int)offset, buffer, size) != 0;
}

static int decode_nal(
    storage_t *decoder,
    const unsigned char *nal,
    unsigned int length,
    unsigned int picture)
{
    unsigned char *buffer = malloc(length + 4);

    if (!buffer)
        return 0;

    buffer[0] = 0;
    buffer[1] = 0;
    buffer[2] = 0;
    buffer[3] = 1;

    memcpy(buffer + 4, nal, length);

    unsigned int offset = 0;
    unsigned int retries = 0;

    while (offset < length + 4) {
        u32 consumed = 0;

        u32 result = h264bsdDecode(
            decoder,
            buffer + offset,
            length + 4 - offset,
            picture,
            &consumed);

        if (result == H264BSD_ERROR ||
            result == H264BSD_PARAM_SET_ERROR ||
            result == H264BSD_MEMALLOC_ERROR ||
            consumed > length + 4 - offset) {
            free(buffer);
            return 0;
        }

        if (!consumed) {
            if ((result == H264BSD_HDRS_RDY ||
                 result == H264BSD_PIC_RDY) &&
                ++retries <= 8)
                continue;

            free(buffer);
            return 0;
        }

        retries = 0;
        offset += consumed;
    }

    free(buffer);
    return 1;
}


#include "aacdec.h"

extern short *aevum_audio_buffer(void);
extern int aevum_audio_start(void);
extern unsigned int aevum_audio_position(void);
extern void aevum_audio_end(void);

#define SYNC_HALF 49152
#define SYNC_BYTES 98304
#define SYNC_RING 196608

static int fill_audio(
    MP4D_demux_t *, int, HAACDecoder,
    unsigned int *, short *);

static HAACDecoder sync_decoder;
static MP4D_demux_t *sync_mp4;
static int sync_track;
static int sync_active;
static unsigned int sync_sample;
static unsigned int sync_previous;
static unsigned int sync_played;
static unsigned int sync_half;
static unsigned int sync_limit;

static int sync_start(MP4D_demux_t *mp4)
{
    sync_active=0;
    sync_track=-1;
    sync_sample=0;
    sync_previous=0;
    sync_played=0;
    sync_half=0;

    for(unsigned int i=0;i<mp4->track_count;i++){
        if(mp4->track[i].object_type_indication==0x40){
            sync_track=i;
            break;
        }
    }

    if(sync_track<0)return 0;

    sync_decoder=AACInitDecoder();
    if(!sync_decoder)return 0;

    AACFrameInfo info;
    memset(&info,0,sizeof(info));

    info.nChans=2;
    info.sampRateCore=48000;
    info.profile=1;

    if(AACSetRawBlockParams(sync_decoder,0,&info))
        goto fail;

    sync_mp4=mp4;
    sync_limit=mp4->track[sync_track].sample_count*4096u;

    short *buffer=aevum_audio_buffer();

    if(fill_audio(mp4,sync_track,sync_decoder,
                  &sync_sample,buffer)<0)
        goto fail;

    if(fill_audio(mp4,sync_track,sync_decoder,
                  &sync_sample,buffer+SYNC_HALF)<0)
        goto fail;


    int audio_result=aevum_audio_start();

    if(audio_result){
        extern int printf(const char *,...);
        printf("HDA initialisation error: %d\n",
               audio_result);
        goto fail;
    }

    {
        extern int printf(const char *,...);
        printf("HDA stream started\n");
    }


    sync_active=1;
    return 1;

fail:
    AACFreeDecoder(sync_decoder);
    return 0;
}

static void sync_stop(void)
{
    if(sync_active){
        aevum_audio_end();
        AACFreeDecoder(sync_decoder);
        sync_active=0;
    }
}

static unsigned int sync_poll(void)
{
    if(!sync_active)return 0;

    unsigned int position=
        aevum_audio_position()%SYNC_RING;

    unsigned int delta=
        (position+SYNC_RING-sync_previous)%SYNC_RING;

    sync_played+=delta;
    sync_previous=position;

    unsigned int current=position>=SYNC_BYTES;

    if(current!=sync_half){
        short *buffer=aevum_audio_buffer();

        int status=fill_audio(
            sync_mp4,sync_track,sync_decoder,
            &sync_sample,buffer+sync_half*SYNC_HALF);

        if(status<0){
            sync_stop();
            return 0;
        }

        __asm__ volatile("mfence":::"memory");
        sync_half=current;
    }

    return sync_played/192;
}

int aevum_play(void (*print)(const char *))
{
    unsigned int size = aevum_video_open();

    if (!size) {
        print("Cannot open A-INTRO.MP4");
        return 0;
    }

    MP4D_demux_t mp4;
    memset(&mp4, 0, sizeof(mp4));

    if (!MP4D_open(&mp4, read_mp4, 0, size)) {
        print("Invalid MP4 container");
        return 0;
    }

    int track = -1;

    for (unsigned int i = 0; i < mp4.track_count; i++) {
        if (mp4.track[i].object_type_indication == 0x21) {
            track = i;
            break;
        }
    }

    if (track < 0) {
        print("No H264 video track");
        MP4D_close(&mp4);
        return 0;
    }

    storage_t *decoder = h264bsdAlloc();

    if (!decoder) {
        MP4D_close(&mp4);
        return 0;
    }

    if (h264bsdInit(decoder, 1) != H264BSD_RDY) {
        h264bsdFree(decoder);
        MP4D_close(&mp4);
        return 0;
    }

    int success = 0;

    for (int type = 0; type < 2; type++) {
        for (int i = 0; i < 32; i++) {
            int length = 0;

            const void *nal = type
                ? MP4D_read_pps(&mp4, track, i, &length)
                : MP4D_read_sps(&mp4, track, i, &length);

            if (!nal || length <= 0)
                break;

            if (!decode_nal(decoder, nal, length, 0)) {
                print(type ? "PPS decoding failed" :
                             "SPS decoding failed");
                goto done;
            }
        }
    }

    
    if(sync_start(&mp4))
        print("AAC audio synchronisation active");
    else
        print("Audio unavailable; video only");

    aevum_video_begin();
    unsigned int start = aevum_video_time();

    unsigned int displayed = 0;

    for (unsigned int i = 0;
         i < mp4.track[track].sample_count; i++) {

        if (aevum_video_stop()) {
            success = 1;
            break;
        }


        sync_poll();

        unsigned int bytes, timestamp, pts, duration;

        int is_sync;

        MP4D_file_offset_t position =
            MP4D_frame_offset(
                &mp4, track, i,
                &bytes, &timestamp, &pts, &duration, &is_sync);

        if (!bytes || bytes > 2097152 ||
            position > 0xffffffffULL) {
            print("Invalid MP4 sample");
            goto done;
        }

        unsigned char *sample = malloc(bytes);

        if (!sample) {
            print("Video memory allocation failed");
            goto done;
        }

        if (aevum_video_read(position, sample, bytes)) {
            print("Video SSD read failed");
            free(sample);
            goto done;
        }

        unsigned int offset = 0;
        int valid = 1;

        while (offset + 4 <= bytes) {
            unsigned int n =
                ((unsigned int)sample[offset] << 24) |
                ((unsigned int)sample[offset+1] << 16) |
                ((unsigned int)sample[offset+2] << 8) |
                sample[offset+3];

            offset += 4;

            if (!n || n > bytes - offset ||
                !decode_nal(decoder, sample + offset, n, i)) {
                valid = 0;
                break;
            }

            offset += n;
        }

        free(sample);

        if (!valid || offset != bytes) {
            print("H264 sample decoding failed");
            goto done;
        }

        u32 id, key, errors;
        unsigned char *picture;

        while ((picture = h264bsdNextOutputPicture(
            decoder, &id, &key, &errors))) {


            unsigned int target = displayed * 1001 / 30;
            unsigned int now;
            unsigned int wait_start=aevum_video_time();

            do {
                now=sync_active
                    ? sync_poll()
                    : aevum_video_time()-start;

                if(now>=target)break;

                if(aevum_video_time()-wait_start>2000){
                    sync_stop();
                    start=aevum_video_time()-target;
                    now=target;
                    break;
                }

                media_yield64();
            } while(1);

            /* Drop late pictures, not audio. */
            if(now<=target+100){
                aevum_video_frame(
                    picture,
                    h264bsdPicWidth(decoder)*16,
                    h264bsdPicHeight(decoder)*16);
            }

            sync_poll();

            displayed++;
        }
    }

    if (!displayed)
        print("Decoder produced no pictures");

    success = displayed != 0;

done:
    if(aevum_video_stop())sync_stop();
    aevum_video_finish();
    if(sync_active && success){
        unsigned int drain=aevum_video_time();
        while(sync_active && sync_played<sync_limit &&
              aevum_video_time()-drain<2000){
            sync_poll();
            media_yield64();
        }
    }

    sync_stop();
    h264bsdShutdown(decoder);
    h264bsdFree(decoder);
    MP4D_close(&mp4);

    print(success ? "Playback ended" : "Video decoding failed");

    return success;
}

#include "aacdec.h"

extern short *aevum_audio_buffer(void);
extern int aevum_audio_start(void);
extern unsigned int aevum_audio_position(void);
extern void aevum_audio_end(void);

#define AUDIO_HALF 49152
#define AUDIO_HALF_BYTES (AUDIO_HALF * 2)

static unsigned char aac_input[16384];
static short aac_output[4096];

static int fill_audio(
    MP4D_demux_t *mp4,
    int track,
    HAACDecoder decoder,
    unsigned int *sample,
    short *destination)
{
    memset(destination, 0, AUDIO_HALF_BYTES);

    for(unsigned int block=0;block<24;block++){

        if(*sample >= mp4->track[track].sample_count)
            return 0;

        unsigned int bytes,dts,pts,duration;
        int sync;

        MP4D_file_offset_t offset =
            MP4D_frame_offset(
                mp4,track,(*sample)++,
                &bytes,&dts,&pts,&duration,&sync);

        if(!bytes || bytes>sizeof(aac_input))
            return -1;

        if(offset>0xffffffffULL)
            return -1;

        if(aevum_video_read(offset,aac_input,bytes))
            return -1;

        unsigned char *input=aac_input;
        int remaining=bytes;

        if(AACDecode(decoder,&input,&remaining,aac_output))
            return -1;

        AACFrameInfo info;
        AACGetLastFrameInfo(decoder,&info);

        if(info.nChans!=2 ||
           info.sampRateOut!=48000 ||
           info.outputSamps!=2048)
            return -1;

        memcpy(destination+block*2048,
               aac_output,4096);
    }

    return 1;
}

int aevum_audio_music(void)
{
    unsigned int size=aevum_video_open();
    if(!size)return 1;

    MP4D_demux_t mp4;
    memset(&mp4,0,sizeof(mp4));

    if(!MP4D_open(&mp4,read_mp4,0,size))
        return 2;

    int track=-1;
    for(unsigned int i=0;i<mp4.track_count;i++){
        if(mp4.track[i].object_type_indication==0x40){
            track=i;
            break;
        }
    }

    if(track<0){
        MP4D_close(&mp4);
        return 3;
    }

    HAACDecoder decoder=AACInitDecoder();

    if(!decoder){
        MP4D_close(&mp4);
        return 4;
    }

    AACFrameInfo info;
    memset(&info,0,sizeof(info));

    info.nChans=2;
    info.sampRateCore=48000;
    info.profile=1;

    int result=5;

    if(AACSetRawBlockParams(decoder,0,&info))
        goto cleanup;

    short *buffer=aevum_audio_buffer();
    unsigned int sample=0;

    int first=fill_audio(
        &mp4,track,decoder,&sample,buffer);

    int second=fill_audio(
        &mp4,track,decoder,&sample,buffer+AUDIO_HALF);

    if(first<0 || second<0)
        goto cleanup;

    if(aevum_audio_start())
        goto cleanup;

    unsigned int half=0;
    unsigned int last=aevum_video_time();

    result=0;

    for(;;){
        unsigned int position=aevum_audio_position();
        unsigned int current=
            position>=AUDIO_HALF_BYTES;

        if(current!=half){

            int status=fill_audio(
                &mp4,track,decoder,&sample,
                buffer+half*AUDIO_HALF);

            if(status<0){
                result=6;
                break;
            }

            __asm__ volatile("mfence":::"memory");

            half=current;
            last=aevum_video_time();

            if(status==0 && sample>=
               mp4.track[track].sample_count){
                unsigned int end=aevum_video_time();
                while(aevum_video_time()-end<1024)
                    media_yield64();
                break;
            }
        }

        if(aevum_video_time()-last>3000){
            result=7;
            break;
        }

        media_yield64();
    }

    aevum_audio_end();

cleanup:
    AACFreeDecoder(decoder);
    MP4D_close(&mp4);

    return result;
}
