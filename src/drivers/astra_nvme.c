#include "astra_nvme.h"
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
 clear(s,64);unsigned id=(++cid)&65535;s[0]=op|(id<<16);s[1]=ns;s[6]=(u32)buf;s[10]=a;s[11]=b;s[12]=c;
 fence();tail[q]=(tail[q]+1)%N;r[(0x1000+(2*q)*stride)/4]=tail[q];
 for(unsigned i=0;i<20000000;i++){u32 status=cq[head[q]][3];if(((status>>16)&1)==phase[q]){fence();if((status&65535)!=id){state=2;return 0;}head[q]++;if(head[q]==N){head[q]=0;phase[q]^=1;}r[(0x1000+(2*q+1)*stride)/4]=head[q];return (status&0xfffe0000u)==0;}__asm__ volatile("pause");}state=2;return 0;
}
static int init(void){if(state)return state==1;state=2;
 for(u32 b=0;b<256;b++)for(u32 d=0;d<32;d++)for(u32 f=0;f<8;f++){
 u32 a=0x80000000u|(b<<16)|(d<<11)|(f<<8);if((pci(a,0)&65535)==65535||pci(a,8)>>8!=0x010802)continue;
 u32 bar=pci(a,16);if((bar&1)||!(bar&~15u)||((bar&6)==4&&pci(a,20)))continue;
 pcw(a,4,(pci(a,4)&65535)|0x406);r=(volatile u32*)(bar&~15u);goto found;}return 0;
 found:;u32 cap=r[0],hi=r[1];stride=4u<<(hi&15);if((cap&65535)<N-1||!(hi&(1u<<5))||((hi>>16)&15)||stride>1024)return 0;
 r[2]=0xffffffff;r[5]=0;if(!ready(0))return 0;
 r[9]=((N-1)<<16)|(N-1);r[10]=(u32)asq;r[11]=0;r[12]=(u32)acq;r[13]=0;fence();r[5]=1|(6u<<16)|(4u<<20);if(!ready(1))return 0;
 if(!submit(0,6,1,data,0,0,0))return 0;
 sectors=le64(data);unsigned fmt=data[26]&15;if(data[128+4*fmt+2]!=9||data[128+4*fmt]||data[129+4*fmt]||!sectors)return 0;
 if(!submit(0,5,0,(void*)iocq,1|((N-1)<<16),1,0))return 0;
 if(!submit(0,1,0,iosq,1|((N-1)<<16),1|(1u<<16),0))return 0;
 state=1;return 1;
}
static int readsector(u64 lba){return state==1&&lba<sectors&&submit(1,2,1,data,(u32)lba,(u32)(lba>>32),0);}
static void hex(u64 v,char *s){const char*h="0123456789abcdef";for(int i=15;i>=0;i--){s[i]=h[(unsigned)v&15];v>>=4;}s[16]=0;}
static int eq(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return *a==*b;}

#define FAT_START 2097152ULL
#define FAT_LENGTH 67108864ULL

static u32 fat_reserved, fat_size, fat_count;
static u32 fat_spc, fat_root, fat_clusters;
static u64 fat_base;

static u16 fat_le16(const u8 *p){
    return (u16)p[0] | ((u16)p[1]<<8);
}

static int fat_read(u64 relative){
    if(relative >= FAT_LENGTH) return 0;
    return readsector(FAT_START + relative);
}

static int aevum_fat_mount(void){
    if(!fat_read(0)) return 0;

    if(data[510]!=0x55 || data[511]!=0xaa)
        return 0;

    if(fat_le16(data+11)!=512) return 0;

    fat_spc=data[13];
    fat_reserved=fat_le16(data+14);
    fat_count=data[16];
    fat_size=le32(data+36);
    fat_root=le32(data+44);

    u32 total=le32(data+32);

    if(!fat_spc || fat_spc>128 ||
       (fat_spc&(fat_spc-1)) ||
       !fat_reserved || !fat_size ||
       !fat_count || fat_count>2 ||
       !total || total>FAT_LENGTH)
        return 0;

    fat_base=(u64)fat_reserved+
             (u64)fat_count*fat_size;

    if(fat_base>=total) return 0;

    fat_clusters=(total-fat_base)/fat_spc;

    if(fat_clusters<65525 ||
       fat_root<2 ||
       fat_root>=fat_clusters+2)
        return 0;

    if((u64)fat_size*128<fat_clusters+2)
        return 0;

    return 1;
}

static int fat_valid(u32 c){
    return c>=2 && c<fat_clusters+2;
}

static u64 fat_cluster_sector(u32 c){
    return fat_base+(u64)(c-2)*fat_spc;
}

static u32 fat_next(u32 c){
    if(!fat_valid(c)) return 0;

    u64 offset=(u64)c*4;

    if(offset/512>=fat_size) return 0;

    if(!fat_read(fat_reserved+offset/512))
        return 0;

    return le32(data+(offset%512))&0x0fffffff;
}

static void fat_name(const u8 *e,char *name){
    unsigned n=0;

    for(unsigned i=0;i<8 && e[i]!=' ';i++)
        name[n++]=e[i];

    if(e[8]!=' '){
        name[n++]='.';
        for(unsigned i=8;i<11 && e[i]!=' ';i++)
            name[n++]=e[i];
    }

    name[n]=0;
}

static unsigned fat_upper(unsigned c){
    return c>='a' && c<='z' ? c-32 : c;
}

static int fat_equal(const char *a,const char *b){
    while(*a && fat_upper(*a)==fat_upper(*b)){
        a++;
        b++;
    }
    return *a==*b;
}

static void fat_cat(u32 c,u32 size,
                    void(*print)(const char*)){
    char line[129];
    unsigned n=0;
    u32 steps=0;

    while(size){
        if(!fat_valid(c) || ++steps>fat_clusters){
            print("Invalid FAT32 cluster chain");
            return;
        }

        for(u32 j=0;j<fat_spc && size;j++){
            if(!fat_read(fat_cluster_sector(c)+j)){
                print("File read failed");
                return;
            }

            for(unsigned k=0;k<512 && size;k++,size--){
                unsigned ch=data[k];

                if(ch==13) continue;

                if(ch==10 || n==128){
                    line[n]=0;
                    print(line);
                    n=0;
                    if(ch==10) continue;
                }

                line[n++]=(ch>=32 && ch<=126)
                          ? ch : '.';
            }
        }

        if(size) c=fat_next(c);
    }

    if(n){
        line[n]=0;
        print(line);
    }
}

static void fat_directory(const char *target,
                          void(*print)(const char*)){
    if(!aevum_fat_mount()){
        print("AEVUM FAT32 mount failed");
        return;
    }

    u32 c=fat_root;

    for(u32 steps=0;steps<fat_clusters;steps++){
        if(!fat_valid(c)){
            print("Invalid directory cluster");
            return;
        }

        for(u32 j=0;j<fat_spc;j++){
            if(!fat_read(fat_cluster_sector(c)+j)){
                print("Directory read failed");
                return;
            }

            for(unsigned i=0;i<512;i+=32){
                u8 *e=data+i;

                if(!e[0]){
                    if(target) print("File not found");
                    return;
                }

                if(e[0]==0xe5 || e[11]==0x0f ||
                   (e[11]&8)) continue;

                char name[13];
                fat_name(e,name);

                if(!target){
                    print(name);
                    continue;
                }

                if(fat_equal(name,target)){
                    if(e[11]&16){
                        print("Not a regular file");
                        return;
                    }

                    u32 first=
                        ((u32)fat_le16(e+20)<<16) |
                        fat_le16(e+26);

                    u32 size=le32(e+28);

                    fat_cat(first,size,print);
                    return;
                }
            }
        }

        c=fat_next(c);

        if(c>=0x0ffffff8){
            if(target) print("File not found");
            return;
        }
    }

    print("Directory chain limit reached");
}

void astra_disk_command(const char *arg,void(*print)(const char*)){char s[17];if(!init()){print("NVMe unavailable or command failed; reboot to retry");return;}
if(eq(arg,"ls")){
    fat_directory(0,print);
    return;
}
if(arg[0]=='c' && arg[1]=='a' &&
   arg[2]=='t' && arg[3]==' '){
    fat_directory(arg+4,print);
    return;
}
if(eq(arg,"list")||eq(arg,"info")){print("NVMe namespace 1, 512-byte sectors, read-only");hex(sectors,s);print("Sector count (hex):");print(s);return;}if(!eq(arg,"partitions")){print("disk list | disk info | disk partitions | disk ls | disk cat FILE");return;}
 if(!readsector(1)||le64(data)!=0x5452415020494645ULL){print("GPT header read failed");return;}u64 start=le64(data+72);u32 count=le32(data+80),size=le32(data+84);if(size!=128||count>128||!count||start>=sectors||((count+3)/4)>sectors-start){print("Unsupported GPT layout");return;}
 print("GPT entries (hex LBA, unverified CRC):");for(u32 i=0;i<count;i++){if(!(i%4)&&!readsector(start+i/4)){print("GPT read failed");return;}u8*p=data+(i%4)*128;unsigned used=0;for(unsigned j=0;j<16;j++)used|=p[j];if(!used)continue;u64 first=le64(p+32),last=le64(p+40);if(first>last||last>=sectors)continue;print("Partition start / end:");hex(first,s);print(s);hex(last,s);print(s);}}


/* Read-only binary FAT32 media access. */

static u32 video_size;
static u32 video_clusters[8192];
static u32 video_cluster_count;

unsigned int aevum_video_open(void)
{
    static const char name[11] = "A-INTRO MP4";
    u32 first = 0;
    video_size = 0;
    video_cluster_count = 0;

    if (!init() || !aevum_fat_mount())
        return 0;

    u32 c = fat_root;

    for (u32 step = 0; step < fat_clusters; step++) {
        if (!fat_valid(c))
            return 0;

        for (u32 j = 0; j < fat_spc; j++) {
            if (!fat_read(fat_cluster_sector(c) + j))
                return 0;

            for (unsigned i = 0; i < 512; i += 32) {
                u8 *e = data + i;

                if (!e[0])
                    return 0;

                if (e[0] == 0xe5 || (e[11] & 0x18))
                    continue;

                unsigned k = 0;
                while (k < 11 && e[k] == name[k])
                    k++;

                if (k != 11)
                    continue;

                first = ((u32)e[21] << 24)
                      | ((u32)e[20] << 16)
                      | ((u32)e[27] << 8)
                      | e[26];

                first &= 0x0fffffff;
                video_size = le32(e + 28);
                goto found;
            }
        }

        c = fat_next(c);
    }

    return 0;

found:
    if (!video_size || !fat_spc)
        return 0;

    u32 bytes = fat_spc * 512;
    u32 needed = (video_size - 1) / bytes + 1;

    if (needed > 8192)
        return 0;

    c = first;

    for (u32 i = 0; i < needed; i++) {
        if (!fat_valid(c))
            return 0;

        video_clusters[i] = c;

        if (i + 1 < needed)
            c = fat_next(c);
    }

    video_cluster_count = needed;
    return video_size;
}

int aevum_video_read(unsigned int offset,
                     void *destination,
                     unsigned int count)
{
    u8 *dst = destination;

    if (!video_cluster_count ||
        offset > video_size ||
        count > video_size - offset)
        return -1;

    while (count) {
        u32 cb = fat_spc * 512;
        u32 index = offset / cb;
        u32 within = offset % cb;
        u32 skip = within % 512;
        u32 n = 512 - skip;

        if (n > count)
            n = count;

        if (index >= video_cluster_count)
            return -1;

        if (!fat_read(
            fat_cluster_sector(video_clusters[index])
            + within / 512))
            return -1;

        for (u32 i = 0; i < n; i++)
            dst[i] = data[skip + i];

        dst += n;
        offset += n;
        count -= n;
    }

    return 0;
}


/* Native Files application interface. */



static int files_scan(
    u32 cluster,
    const char *target,
    aevum_file_entry *entries,
    int capacity
){
    int count=0;

    for(u32 step=0;step<fat_clusters;step++){
        if(!fat_valid(cluster))return -1;

        for(u32 j=0;j<fat_spc;j++){
            if(!fat_read(fat_cluster_sector(cluster)+j))
                return -1;

            for(unsigned i=0;i<512;i+=32){
                u8 *e=data+i;

                if(!e[0])return count;
                if(e[0]==0xe5 || e[11]==0x0f ||
                   (e[11]&8) || e[0]=='.')continue;

                char name[13];
                fat_name(e,name);

                if(target && !fat_equal(name,target))
                    continue;

                if(count>=capacity)return count;

                aevum_file_entry *item=&entries[count++];

                for(unsigned k=0;k<13;k++){
                    item->name[k]=name[k];
                    if(!name[k])break;
                }

                item->size=le32(e+28);
                item->cluster=(
                    ((u32)fat_le16(e+20)<<16) |
                    fat_le16(e+26)
                )&0x0fffffff;

                item->directory=!!(e[11]&16);

                if(target)return count;
            }
        }

        cluster=fat_next(cluster);
        if(cluster>=0x0ffffff8)return count;
    }

    return -1;
}

static u32 files_resolve(const char *path){
    u32 cluster=fat_root;

    while(*path){
        while(*path=='/')path++;
        if(!*path)break;

        char name[13];
        unsigned n=0;

        while(*path && *path!='/'){
            if(n>=12)return 0;
            name[n++]=*path++;
        }

        name[n]=0;

        aevum_file_entry item;

        if(files_scan(cluster,name,&item,1)!=1 ||
           !item.directory)return 0;

        cluster=item.cluster;
    }

    return cluster;
}

int aevum_files_list(
    const char *path,
    aevum_file_entry *entries,
    int capacity
){
    if(!init() || !aevum_fat_mount())return -1;

    u32 cluster=files_resolve(path);
    if(!cluster)return -1;

    return files_scan(cluster,0,entries,capacity);
}

int aevum_files_preview(
    u32 cluster,
    u32 size,
    char *buffer,
    unsigned capacity
){
    if(!capacity)return -1;
    buffer[0]=0;
    if(!size)return 0;

    if(!fat_valid(cluster) ||
       !fat_read(fat_cluster_sector(cluster)))
        return -1;

    unsigned n=size;
    if(n>512)n=512;
    if(n>=capacity)n=capacity-1;

    for(unsigned i=0;i<n;i++){
        unsigned ch=data[i];
        buffer[i]=(ch==10 || ch==13 ||
                   (ch>=32 && ch<=126))?ch:'.';
    }

    buffer[n]=0;
    return n;
}
