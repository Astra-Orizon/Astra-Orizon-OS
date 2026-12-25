typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#define DMA_LOW(p) ((u32)(u64)(p))
#define DMA_HIGH(p) ((u32)((u64)(p)>>32))
#define IDENTITY_LIMIT 0x1000000000ULL

static int audio_active;


static volatile u8 *hda;
static u32 stream;

static u64 pci_bar64(u32 a);

static short pcm[49152 * 2] __attribute__((aligned(4096)));
static u32 bdl[8] __attribute__((aligned(128)));

#define R8(x) (*(volatile u8 *)(hda+(x)))
#define R16(x) (*(volatile u16 *)(hda+(x)))
#define R32(x) (*(volatile u32 *)(hda+(x)))

static void out(u16 p,u32 v){
    __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p));
}

static u32 in(u16 p){
    u32 v;
    __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p));
    return v;
}

static u32 pci(u32 a,u32 r){
    out(0xcf8,a|r);
    return in(0xcfc);
}

static void pcw(u32 a,u32 r,u32 v){
    out(0xcf8,a|r);
    out(0xcfc,v);
}

static u64 pci_bar64(u32 a)
{
    u32 low=pci(a,16);

    if(low&1)return 0;
    if((low&6)!=0 && (low&6)!=4)return 0;

    u64 address=(u64)(low&~15u);

    if((low&6)==4)
        address|=(u64)pci(a,20)<<32;

    return address;
}

static int dma_valid(const void *p,u64 size)
{
    u64 address=(u64)p;

    if(!size || address>=IDENTITY_LIMIT ||
       size>IDENTITY_LIMIT-address)
        return 0;

    if(!(R16(0)&1) &&
       address+size-1>0xffffffffULL)
        return 0;

    return 1;
}

static int wait32(u32 r,u32 mask,u32 value){
    for(u32 i=0;i<10000000;i++){
        if((R32(r)&mask)==value)return 1;
        __asm__ volatile("pause");
    }
    return 0;
}

static int immediate_verb(u32 node,u32 command,u32 payload,u32 *response){
    for(u32 i=0;i<1000000;i++){
        if(!(R16(0x68)&1))goto ready;
    }
    return 0;
ready:
    R16(0x68)=2;
    R32(0x60)=(node<<20)|(command<<8)|payload;
    R16(0x68)=1;
    for(u32 i=0;i<1000000;i++){
        if((R16(0x68)&3)==2){
            if(response)*response=R32(0x64);
            R16(0x68)=2;
            return 1;
        }
    }
    return 0;
}



static volatile u32 corb[256]
    __attribute__((aligned(128)));

static volatile u32 rirb[512]
    __attribute__((aligned(128)));

static u32 command_wp;
static u32 response_rp;
static u32 ring_mask;
static int ring_active;

static void delay_ticks(u32 ticks){
    u32 start=R32(0x30);
    for(u32 i=0;i<10000000;i++){
        if((u32)(R32(0x30)-start)>=ticks)
            break;
        __asm__ volatile("pause");
    }
}

static int setup_rings(void){
    R8(0x4c)=0;
    R8(0x5c)=0;

    u8 sizes=R8(0x4e)&R8(0x5e);

    if(sizes&0x40){
        R8(0x4e)=2;
        R8(0x5e)=2;
        ring_mask=255;
    }else if(sizes&0x20){
        R8(0x4e)=1;
        R8(0x5e)=1;
        ring_mask=15;
    }else if(sizes&0x10){
        R8(0x4e)=0;
        R8(0x5e)=0;
        ring_mask=1;
    }else return 0;

    if(!dma_valid((const void *)corb,sizeof(corb)) ||
       !dma_valid((const void *)rirb,sizeof(rirb)))
        return 0;

    R32(0x40)=DMA_LOW(corb);
    R32(0x44)=DMA_HIGH(corb);
    R32(0x50)=DMA_LOW(rirb);
    R32(0x54)=DMA_HIGH(rirb);

    R16(0x48)=0;
    R16(0x4a)=0x8000;

    for(u32 i=0;i<1000000;i++)
        if(R16(0x4a)&0x8000)break;

    R16(0x4a)=0;

    for(u32 i=0;i<1000000;i++)
        if(!(R16(0x4a)&0x8000))break;

    R16(0x58)=0x8000;
    R16(0x5a)=1;

    command_wp=0;
    response_rp=0;

    R8(0x5d)=5;
    R8(0x5c)=2;
    R8(0x4c)=2;

    ring_active=1;
    return 1;
}

static int verb(u32 node,u32 command,
                u32 payload,u32 *response){

    if(!ring_active){
        if(immediate_verb(node,command,
                          payload,response))
            return 1;

        if(!setup_rings())return 0;
    }

    command_wp=(command_wp+1)&ring_mask;

    corb[command_wp]=(node<<20)|
                     (command<<8)|payload;

    __asm__ volatile("mfence":::"memory");
    R16(0x48)=command_wp;

    for(u32 i=0;i<10000000;i++){
        u32 wp=R16(0x58)&ring_mask;

        while(response_rp!=wp){
            response_rp=(response_rp+1)&ring_mask;

            u32 value=rirb[response_rp*2];
            u32 ext=rirb[response_rp*2+1];

            if(ext&0x10)continue;
            if((ext&15)!=0)continue;

            if(response)*response=value;
            return 1;
        }

        __asm__ volatile("pause");
    }

    return 0;
}

static int connected(u32 pin, int digital){
    u32 sense=0;
    if(!verb(pin,0xf09,0,&sense))return 0;
    if(digital)
        return !!(sense&0x80000000u);
    return !!(sense&0x80000000u);
}

static int analog_route(u32 dac,u32 mixer,u32 pin,int hp){
    return
        verb(dac,0x705,0,0) &&
        verb(pin,0x705,0,0) &&
        verb(dac,0x706,0x10,0) &&
        verb(dac,0x200,0x0011,0) &&
        verb(dac,0x300,0xb03c,0) &&
        verb(mixer,0x300,0x7000,0) &&
        verb(mixer,0x300,0x7180,0) &&
        (!hp || verb(pin,0x701,3,0)) &&
        verb(pin,0x707,hp?0xc0:0x40,0) &&
        verb(pin,0x300,0xb000,0) &&
        verb(pin,0x70c,2,0);
}

static int digital_route(u32 dac,u32 pin,int nvidia){
    verb(1,0x705,0,0);
    verb(dac,0x705,0,0);
    verb(pin,0x705,0,0);

    if(nvidia){
        verb(pin,0x735,0,0);
        if(!verb(pin,0x701,0,0))return 0;
    }

    if(!verb(dac,0x706,0x10,0))return 0;
    if(!verb(dac,0x200,0x0011,0))return 0;
    if(!verb(dac,0x70d,0,0))return 0;
    if(!verb(dac,0x70e,2,0))return 0;
    if(!verb(dac,0x70d,0x81,0))return 0;
    if(!verb(pin,0x707,0x40,0))return 0;

    if(nvidia){
        verb(dac,0x72d,1,0);

        for(u32 i=0;i<8;i++){
            u32 channel=i<2?i:15;
            verb(pin,0x734,(channel<<4)|i,0);
        }

        static const u8 packet[14]={
            0x84,0x01,0x0a,0x70,
            0x01,0,0,0,0,0,0,0,0,0
        };

        verb(pin,0x730,0,0);
        verb(pin,0x732,0,0);
        verb(pin,0x730,0,0);

        for(u32 i=0;i<sizeof(packet);i++)
            verb(pin,0x731,packet[i],0);

        verb(pin,0x730,0,0);
        verb(pin,0x732,0xc0,0);
    }

    return 1;
}

static int codec_error=0;


/* ETNA_GPU_HDMI */
static u32 etna_pci, etna_stage;
static u32 etna_sor, etna_head;
static u32 etna_pin, etna_dev;

static u8 etna_eld[96];
static u32 eld_size;

/* Baseline ELD for HDMI. Accept a checksum-valid digital EDID with a CTA
 * HDMI vendor block and an LPCM SAD supporting our exact stream format. */
void aevum_audio_edid(const u8 *edid,u32 size){
    static const u8 header[]={0,255,255,255,255,255,255,0};
    u32 name_size=0, count=0, rev=0;
    int pcm_ok=0, hdmi_sink=0;
    eld_size=0;
    if(size<256 || size!=(1u+edid[126])*128 || !(edid[20]&128))return;
    for(unsigned i=0;i<8;i++)if(edid[i]!=header[i])return;
    for(unsigned i=0;i<sizeof(etna_eld);i++)etna_eld[i]=0;
    for(unsigned i=0;i<4;i++)etna_eld[16+i]=edid[8+i];
    for(unsigned p=54;p<=108;p+=18){
        if(edid[p] || edid[p+1] || edid[p+2] || edid[p+3]!=0xfc)continue;
        while(name_size<13 && edid[p+5+name_size]>=32){
            etna_eld[20+name_size]=edid[p+5+name_size];
            name_size++;
        }
        break;
    }
    for(unsigned off=0;off<size;off+=128){
        const u8 *b=edid+off;
        u8 sum=0;
        for(unsigned i=0;i<128;i++)sum+=b[i];
        if(sum)return;
        if(!off || b[0]!=2 || b[1]<3 || !b[2])continue;
        if(b[2]<4 || b[2]>127)return;
        rev=b[1];
        for(unsigned p=4;p<b[2];){
            unsigned tag=b[p]>>5,n=b[p++]&31;
            if(p+n>b[2])return;
            if(tag==3 && n>=3 && b[p]==3 && b[p+1]==12 && b[p+2]==0)hdmi_sink=1;
            if(tag==4 && n)etna_eld[7]=b[p]&127;
            if(tag==1){
                if(n%3)return;
                for(unsigned i=0;i<n && count<15;i+=3){
                    const u8 *sad=b+p+i;
                    if((sad[0]>>3)==1 && (sad[0]&7)>=1 && (sad[1]&4) && (sad[2]&1))pcm_ok=1;
                    for(unsigned j=0;j<3;j++)etna_eld[20+name_size+3*count+j]=sad[j];
                    count++;
                }
            }
            p+=n;
        }
    }
    if(!pcm_ok || !hdmi_sink)return;
    etna_eld[0]=2u<<3;
    etna_eld[2]=(16+name_size+3*count+3)/4;
    etna_eld[4]=((rev&7)<<5)|name_size;
    etna_eld[5]=count<<4;
    eld_size=4+4*etna_eld[2];
}

/* Only use a live HDMI ELD that advertises stereo, 48 kHz, 16-bit PCM. */
static int monitor_pcm(u32 pin){
    u32 sense,size,val;
    u8 data[96];
    if(!verb(pin,0xf09,0,&sense) || (sense>>30)!=3 ||
       !verb(pin,0xf2e,8,&size) || size<20)return 0;
    if(size>sizeof(data))size=sizeof(data);
    for(unsigned i=0;i<size;i++){
        if(!verb(pin,0xf2f,i,&val) || !(val>>31))return 0;
        data[i]=(u8)val;
        if(i==2){
            unsigned baseline=4u+4u*data[2];
            if(baseline<20 || baseline>size)return 0;
            size=baseline;
        }
    }
    unsigned start=20+(data[4]&31),end=start+3*(data[5]>>4);
    if(data[0]>>3!=2 || (data[5]&12) || end>size || end>4u+4u*data[2])return 0;
    for(unsigned i=start;i<end;i+=3)
        if((data[i]>>3)==1 && (data[i]&7) && (data[i+1]&4) && (data[i+2]&1))return 1;
    return 0;
}

static void gpu_mask(volatile u32 *gpu,
                     u32 reg,u32 mask,u32 value)
{
    gpu[reg/4] =
        (gpu[reg/4] & ~mask) | (value & mask);
}

static int etna_gpu_hdmi(void)
{
    etna_stage=1;
    etna_pin=0;

    if(!verb(1,0x705,0,0))return 0;
    delay_ticks(240000);
    if(!eld_size || etna_eld[16]!=0x26 || etna_eld[17]!=0xcd ||
       etna_eld[18]!=0x2f || etna_eld[19]!=0x61){
        for(u32 dev=0;dev<4;dev++){
            if(verb(5,0x735,dev,0) && monitor_pcm(5)){
                etna_pin=5;
                etna_dev=dev;
                goto selected;
            }
        }
        return 0;
    }

    u32 a=etna_pci & ~0x700u;

    if(pci(a,0)!=0x250710deu)
        return 0;

    u64 bar=pci_bar64(a);

    if(!bar || bar>IDENTITY_LIMIT-0x1100000ULL ||
       !(pci(a,4)&2))
        return 0;

    volatile u32 *gpu=(volatile u32 *)bar;

    etna_stage=2;

    u32 outputs=(gpu[0x610060/4]>>8)&255;
    u32 audio=gpu[0x08a15c/4]&255;
    u32 found=0;

    /* Armed SOR state and HDA capability: Nouveau ga102/gv100. */
    for(u32 sor=0;sor<8;sor++){
        if(!(outputs&(1u<<sor)))
            continue;

        u32 state=gpu[(0x688300+sor*32)/4];
        u32 proto=(state>>8)&15;
        u32 heads=state&255;

        if(proto!=1 && proto!=2 && proto!=5)
            continue;

        if(!heads || (heads&(heads-1)) ||
           heads>8)
            continue;

        if(!(audio&(1u<<sor)))
            continue;

        if(++found!=1)
            return 0;

        etna_sor=sor;
        etna_head=0;

        while(!(heads&(1u<<etna_head)))
            etna_head++;
    }

    if(found!=1)
        return 0;

    etna_stage=3;

    u32 hoff=etna_head*0x800;
    u32 hdmi=etna_head*0x400;
    u32 soff=etna_sor*0x30+etna_head*4;

    u32 ctrl=gpu[(0x6165c0+hoff)/4];
    u32 packets=(ctrl>>16)&31;

    if(!(ctrl&0x40000000u) || !packets){
        u32 timing=0x68a000+etna_head*0x400;

        u32 total=gpu[(timing+0x64)/4]&65535;
        u32 end=gpu[(timing+0x6c)/4]&65535;
        u32 start=gpu[(timing+0x70)/4]&65535;

        if(!total || start>=total ||
           end>=start)
            return 0;

        u32 blank=total-start+end;

        if(blank<106)
            return 0;

        packets=(blank-74)/32;

        if(packets>31)
            packets=31;
    }

    etna_stage=4;

    /* HDMI general control and audio clock. */
    gpu_mask(gpu,0x6f00c0+hdmi,1,0);
    gpu[(0x6f00cc+hdmi)/4]=0x10;
    gpu_mask(gpu,0x6f00c0+hdmi,1,1);

    gpu[(0x6f0080+hdmi)/4]=0x82000000u;

    gpu_mask(gpu,0x6165c0+hoff,
             0x401f007fu,
             0x40000000u|(packets<<16)|56);

    /* Publish monitor presence and ELD. */
    gpu_mask(gpu,0x616528+hoff,
             0x70,etna_head<<4);

    gpu_mask(gpu,0x10ec10+soff,
             0x80000001u,0x80000001u);

    for(u32 i=0;i<sizeof(etna_eld);i++)
        gpu[(0x10ec00+soff)/4]=
            (i<<8)|etna_eld[i];

    gpu_mask(gpu,0x10ec10+soff,
             0x80000002u,0x80000002u);

    __asm__ volatile("mfence":::"memory");

    delay_ticks(240000);

    etna_stage=5;

    /* The board routes this connector to pin 5. device_entry selects the
     * active head. Confirm the published identity through the codec. */
    etna_dev=etna_head;
    if(verb(5,0x735,etna_dev,0) && monitor_pcm(5)){
        for(u32 i=16;i<20;i++){
            u32 val;
            if(!verb(5,0xf2f,i,&val) || !(val>>31) || (u8)val!=etna_eld[i])return 0;
        }
        etna_pin=5;
        goto selected;
    }
    return 0;

selected:

    etna_stage=6;

    u32 pin=etna_pin;
    u32 dac=8;

    u32 connection,route,format,tag,control,transmit;
    if(!verb(pin,0xf02,0,&connection) || (connection&255)!=dac)return 0;
    if(!verb(pin,0x735,etna_dev,0) ||
       !verb(pin,0x701,0,0) ||
       !verb(dac,0x706,0x10,0) ||
       !verb(dac,0x200,0x0011,0) ||
       !verb(dac,0x70d,0x81,0) ||
       !verb(dac,0x70e,2,0) ||
       !verb(dac,0x72d,1,0) ||
       !verb(pin,0x707,0x40,0))
        return 0;

    for(u32 i=0;i<8;i++){
        u32 channel=i<2?i:15;
        if(!verb(pin,0x734,(channel<<4)|i,0))return 0;
    }
    static const u8 packet[14]={0x84,1,10,0x70,1};
    if(!verb(pin,0x730,0,0) || !verb(pin,0x732,0,0))return 0;
    for(unsigned i=0;i<sizeof(packet);i++)
        if(!verb(pin,0x731,packet[i],0))return 0;
    if(!verb(pin,0x730,0,0) || !verb(pin,0x732,0xc0,0) ||
       !verb(pin,0xf01,0,&route) || (route&255) ||
       !verb(dac,0xf06,0,&tag) || (tag&255)!=0x10 ||
       !verb(dac,0xa00,0,&format) || (format&65535)!=0x11 ||
       !verb(pin,0xf07,0,&control) || !(control&0x40) ||
       !verb(pin,0xf32,0,&transmit) || (transmit&0xc0)!=0xc0)return 0;
    etna_stage=7;

    return 1;
}

static int configure_codec(u32 kind,u32 codec){
    if(kind==1 && codec==0x10de009fu &&
       pci(etna_pci&~0x700u,0)==0x250710deu)
        {int ok=etna_gpu_hdmi(); if(!ok)codec_error=40+etna_stage; return ok;}

    if(kind==0){
        if(codec!=0x10ec0897u)return 0;
        if(!verb(1,0x705,0,0))return 0;

        if(connected(0x1b,0))
            return analog_route(5,0x0f,0x1b,1);

        if(connected(0x14,0))
            return analog_route(2,0x0c,0x14,0);

        return 0;
    }

    if(kind==1){
        if((codec>>16)!=0x10de)return 0;

        verb(1,0x705,0,0);

        if(codec==0x10de009f){
            u32 check=0;

            codec_error=31;
            if(!verb(1,0x705,0,0))return 0;
            delay_ticks(240000);

            codec_error=32;
            if(!verb(5,0x735,0,0))return 0;

            codec_error=33;
            if(!verb(5,0x701,0,0))return 0;

            codec_error=34;
            if(!verb(8,0x706,0x10,0))return 0;

            codec_error=35;
            if(!verb(8,0x200,0x0011,0))return 0;

            codec_error=36;
            if(!verb(8,0x70d,0x01,0))return 0;

            verb(8,0x70e,2,0);
            verb(8,0x724,0,0);
            verb(8,0x72d,1,0);

            codec_error=37;
            if(!verb(5,0x707,0x40,0))return 0;

            for(u32 i=0;i<8;i++){
                u32 ch=i<2?i:15;
                verb(5,0x734,(ch<<4)|i,0);
            }

            static const u8 packet[14]={
                0x84,0x01,0x0a,0x70,
                0x01,0,0,0,0,0,0,0,0,0
            };

            verb(5,0x732,0,0);
            verb(5,0x730,0,0);

            for(u32 i=0;i<14;i++)
                verb(5,0x731,packet[i],0);

            verb(5,0x730,0,0);
            verb(5,0x732,0xc0,0);

            codec_error=38;
            if(!verb(8,0xf06,0,&check))return 0;
            if((check&255)!=0x10)return 0;

            codec_error=39;
            if(!verb(5,0xf07,0,&check))return 0;
            if(!(check&0x40))return 0;

            codec_error=0;
            return 1;
        }

        for(u32 pin=4;pin<=7;pin++){
            verb(pin,0x735,0,0);
            if(connected(pin,1) &&
               digital_route(8,pin,1))
                return 1;
        }

        return 0;
    }

    if(kind==2){
        if(codec!=0x1002aa01u)return 0;

        for(u32 dac=2;dac<=12;dac+=2){
            if(connected(dac+1,1) &&
               digital_route(dac,dac+1,0))
                return 1;
        }

        return 0;
    }

    /* Original QEMU output codec. */
    return
        verb(1,0x705,0,0) &&
        verb(2,0x705,0,0) &&
        verb(2,0x706,0x10,0) &&
        verb(2,0x200,0x0011,0) &&
        verb(2,0x300,0xb030,0) &&
        verb(3,0x707,0x40,0);
}

static int start_controller(u32 a,u32 kind){
    etna_pci=a;
    etna_stage=0;
    etna_sor=etna_head=etna_pin=etna_dev=0;

    u64 bar=pci_bar64(a);

    if(!bar || bar>IDENTITY_LIMIT-0x4000ULL)
        return 1;

    audio_active=0;
    stream=0;

    pcw(a,4,(pci(a,4)&65535)|6);
    hda=(volatile u8 *)bar;

    ring_active=0;
    R8(0x4c)=0;
    R8(0x5c)=0;
    R32(8)=0;
    if(!wait32(8,1,0))return 2;
    for(u32 i=0;i<1000000;i++)
        __asm__ volatile("pause");
    R32(8)=1;
    if(!wait32(8,1,1))return 3;

    for(u32 i=0;i<1000000;i++)
        __asm__ volatile("pause");

    R32(0x20)=0;
    R8(0x4c)=0;
    R8(0x5c)=0;

    delay_ticks(48000);

    u32 response=0;
    if(!verb(0,0xf00,0,&response))return 4;

    codec_error=0;
    if(!configure_codec(kind,response))
        return codec_error?codec_error:5;

    if(!dma_valid(pcm,sizeof(pcm)) ||
       !dma_valid(bdl,sizeof(bdl)))
        return 11;

    bdl[0]=DMA_LOW(pcm);
    bdl[1]=DMA_HIGH(pcm);
    bdl[2]=sizeof(pcm)/2;
    bdl[3]=0;

    bdl[4]=DMA_LOW(pcm+49152);
    bdl[5]=DMA_HIGH(pcm+49152);
    bdl[6]=sizeof(pcm)/2;
    bdl[7]=0;

    u32 inputs=(R16(0)>>8)&15;
    u32 outputs=(R16(0)>>12)&15;
    if(!outputs)return 6;

    u32 s=0x80+inputs*0x20;
    stream=s;

    R8(s)=0;
    R8(s)=1;
    if(!wait32(s,1,1))return 7;
    R8(s)=0;
    if(!wait32(s,1,0))return 7;

    R8(s+3)=0x1c;
    R32(s+8)=sizeof(pcm);
    R16(s+12)=1;
    R16(s+18)=0x0011;
    R32(s+24)=DMA_LOW(bdl);
    R32(s+28)=DMA_HIGH(bdl);
    R8(s+2)=0x10;

    if(kind==1){
        R8(s+2)&=0xfc;
    }

    __asm__ volatile("mfence":::"memory");

    R8(s)=2;

    if(!wait32(s,2,2)){
        R8(s)=0;
        return 8;
    }

    u32 position=R32(s+4);
    delay_ticks(240000);

    if(R32(s+4)==position){
        R8(s)=0;
        return 9;
    }

    audio_active=1;
    return 0;
}


static int hda_start(void){
    static const u32 vendors[]={
        0x10de,0x1002,0x1022,0x8086
    };
    static const u32 kinds[]={1,2,0,3};
    int failure=10;

    for(u32 index=0;index<4;index++){
        for(u32 b=0;b<256;b++)
        for(u32 d=0;d<32;d++)
        for(u32 f=0;f<8;f++){
            u32 a=0x80000000u|(b<<16)|(d<<11)|(f<<8);
            u32 id=pci(a,0);

            if((id&65535)!=vendors[index])continue;
            if((pci(a,8)>>16)!=0x0403)continue;

            int result=start_controller(a,kinds[index]);

            if(result==0)return 0;
            if(index==0)
                return result>=31?result:20+result;
            if(failure==10)failure=20+result;
        }
    }
    return failure;
}

short *aevum_audio_buffer(void){
    return pcm;
}

int aevum_audio_start(void){
    return hda_start();
}

unsigned int aevum_audio_position(void){
    if(!audio_active || !hda || !stream)
        return 0;

    return R32(stream+4);
}

void aevum_audio_end(void){
    if(!audio_active || !hda || !stream)
        return;

    R8(stream)=0;
    wait32(stream,2,0);

    audio_active=0;
}

int aevum_audio_test(void){
    /* Generate a quiet 440 Hz triangle wave. */
    u32 phase=0;
    for(u32 i=0;i<49152;i++){
        phase+=440;
        if(phase>=48000)phase-=48000;
        int x=phase<24000 ? phase : 48000-phase;
        short sample=(short)((x-12000)/4);
        pcm[i*2]=sample;
        pcm[i*2+1]=sample;
    }


    return hda_start();
}


static void probe_hex(void (*print)(const char *),
                      const char *label, u32 value)
{
    char line[80];
    unsigned n = 0;
    const char *hex = "0123456789ABCDEF";

    while (*label && n < 60)
        line[n++] = *label++;

    line[n++] = ' ';
    line[n++] = '0';
    line[n++] = 'x';

    for (int i = 28; i >= 0; i -= 4)
        line[n++] = hex[(value >> i) & 15];

    line[n] = 0;
    print(line);
}

static void probe_verb(void (*print)(const char *),
                       const char *label,
                       u32 node, u32 cmd, u32 payload)
{
    u32 value;

    if (verb(node, cmd, payload, &value))
        probe_hex(print, label, value);
    else
        print("Codec query failed");
}

void aevum_audio_probe(void (*print)(const char *))
{
    int result = aevum_audio_test();
    probe_hex(print, "Audio result:", result);
    probe_hex(print, "Firmware ELD bytes:", eld_size);
    probe_hex(print, "GPU stage:", etna_stage);
    probe_hex(print, "GPU output:", etna_sor);
    probe_hex(print, "GPU head:", etna_head);
    probe_hex(print, "GPU pin:", etna_pin);
    probe_hex(print, "GPU device:", etna_dev);


    if (result){
        if(etna_stage){
            probe_verb(print, "Pin 5 device:", 5, 0xf35, 0);
            probe_verb(print, "Pin 5 sense:", 5, 0xf09, 0);
            probe_verb(print, "ELD buffer size:", 5, 0xf2e, 8);
        }
        return;
    }

    u32 codec = 0;
    verb(0, 0xf00, 0, &codec);
    probe_hex(print, "Codec:", codec);

    if (codec == 0x10de009f) {
        probe_verb(print, "Device:", 5, 0xf35, 0);
        probe_verb(print, "Pin sense:", 5, 0xf09, 0);
        probe_verb(print, "ELD size:", 5, 0xf2e, 8);
        probe_verb(print, "ELD byte:", 5, 0xf2f, 0);
        probe_verb(print, "Pin control:", 5, 0xf07, 0);
        probe_verb(print, "Converter:", 8, 0xf06, 0);
        probe_verb(print, "Format:", 8, 0xa00, 0);
        probe_verb(print, "DIP transmit:", 5, 0xf32, 0);
    }

    probe_hex(print, "DMA position 1:", R32(stream+4));
    delay_ticks(2400000);
    probe_hex(print, "DMA position 2:", R32(stream+4));
    probe_hex(print, "Stream status:", R8(stream+3));

    for (int i = 0; i < 10; i++)
        delay_ticks(2400000);

    aevum_audio_end();
}
