
static void nvlog(const char *s)
{
    while(*s){
        unsigned char status;

        do {
            __asm__ volatile(
                "inb %1,%0"
                :"=a"(status)
                :"Nd"((unsigned short)0x3fd));
        }while(!(status&0x20));

        __asm__ volatile(
            "outb %0,%1"
            ::"a"((unsigned char)*s++),
              "Nd"((unsigned short)0x3f8));
    }
}

static int nvfail(const char *s)
{
    nvlog("[NVMe FAIL] ");
    nvlog(s);
    nvlog("\r\n");
    return 0;
}


typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#define N 16
#define AL __attribute__((aligned(4096)))
static volatile u32 *r;
static u32 asq[N][16] AL, iosq[N][16] AL;
static volatile u32 acq[N][4] AL, iocq[N][4] AL;
static u8 data[4096] AL;
static unsigned tail[2],head[2],phase[2]={1,1},stride, cid, state;
static u64 sectors;
static void out(u16 p,u32 v){__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p));}
static u32 in(u16 p){u32 v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p));return v;}
static u32 pci(u32 a,u32 off){out(0xcf8,a|off);return in(0xcfc);}
static void pcw(u32 a,u32 off,u32 v){out(0xcf8,a|off);out(0xcfc,v);}
static void fence(void){__asm__ volatile("mfence":::"memory");}
static void clear(void *p,unsigned n){u8 *b=p;while(n--)*b++=0;}
static u32 le32(const u8*p){return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
static u64 le64(const u8*p){return le32(p)|((u64)le32(p+4)<<32);}
static int ready(unsigned want){for(unsigned i=0;i<20000000;i++){u32 s=r[7];if(s&2)return 0;if((s&1)==want)return 1;__asm__ volatile("pause");}return 0;}
static int submit(unsigned q,u32 op,u32 ns,void *buf,u32 a,u32 b,u32 c){
 u32 *s=q?iosq[tail[q]]:asq[tail[q]]; volatile u32 (*cq)[4]=q?iocq:acq;
 clear(s,64);unsigned id=(++cid)&65535;s[0]=op|(id<<16);s[1]=ns;s[6]=(u32)(u64)buf;s[7]=(u32)((u64)buf>>32);s[10]=a;s[11]=b;s[12]=c;
 fence();tail[q]=(tail[q]+1)%N;r[(0x1000+(2*q)*stride)/4]=tail[q];
 for(unsigned i=0;i<20000000;i++){u32 status=cq[head[q]][3];if(((status>>16)&1)==phase[q]){fence();if((status&65535)!=id){state=2;return 0;}head[q]++;if(head[q]==N){head[q]=0;phase[q]^=1;}r[(0x1000+(2*q+1)*stride)/4]=head[q];return (status&0xfffe0000u)==0;}__asm__ volatile("pause");}state=2;return 0;
}
static int init(void){if(state)return state==1;state=2;
 for(u32 b=0;b<256;b++)for(u32 d=0;d<32;d++)for(u32 f=0;f<8;f++){
 u32 a=0x80000000u|(b<<16)|(d<<11)|(f<<8);if((pci(a,0)&65535)==65535||pci(a,8)>>8!=0x010802)continue;
 u32 bar=pci(a,16);
 if(bar&1)continue;

 u64 address=(u64)(bar&~15u);

 if((bar&6)==4)
     address|=(u64)pci(a,20)<<32;

 if(!address || address>=0x1000000000ULL)
     continue;

 pcw(a,4,(pci(a,4)&65535)|0x406);

 r=(volatile u32*)address;
 goto found;}return nvfail("PCI controller not found");
 found:;nvlog("[NVMe OK] PCI controller found\r\n");u32 cap=r[0],hi=r[1];stride=4u<<(hi&15);if((cap&65535)<N-1||!(hi&(1u<<5))||((hi>>16)&15)||stride>1024)return nvfail("Unsupported CAP register");
 r[2]=0xffffffff;r[5]=0;if(!ready(0))return nvfail("Controller reset");
 r[9]=((N-1)<<16)|(N-1);r[10]=(u32)(u64)asq;r[11]=(u32)((u64)asq>>32);r[12]=(u32)(u64)acq;r[13]=(u32)((u64)acq>>32);fence();r[5]=1|(6u<<16)|(4u<<20);if(!ready(1))return nvfail("Controller enable");nvlog("[NVMe OK] Controller enabled\r\n");
 if(!submit(0,6,1,data,0,0,0))return nvfail("Identify namespace");nvlog("[NVMe OK] Namespace identified\r\n");
 sectors=le64(data);unsigned fmt=data[26]&15;if(data[128+4*fmt+2]!=9||data[128+4*fmt]||data[129+4*fmt]||!sectors)return nvfail("Namespace sector format");
 if(!submit(0,5,0,(void*)iocq,1|((N-1)<<16),1,0))return nvfail("Create completion queue");
 if(!submit(0,1,0,iosq,1|((N-1)<<16),1|(1u<<16),0))return nvfail("Create submission queue");
 state=1;return 1;
}
static int readsector(u64 lba){return state==1&&lba<sectors&&submit(1,2,1,data,(u32)lba,(u32)(lba>>32),0);}
static void hex(u64 v,char *s){const char*h="0123456789abcdef";for(int i=15;i>=0;i--){s[i]=h[(unsigned)v&15];v>>=4;}s[16]=0;}
static int eq(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return *a==*b;}



int model_disk_init(void)
{
    return init();
}

u64 model_disk_size(void)
{
    return sectors * 512ULL;
}

int model_disk_read(u64 lba, void *destination,
                    unsigned count)
{
    if(state != 1 || !count || count > 8 ||
       lba >= sectors || count > sectors-lba)
        return 0;

    if((u64)destination & 4095)
        return 0;

    return submit(1,2,1,destination,
                  (u32)lba,
                  (u32)(lba>>32),
                  count-1);
}
