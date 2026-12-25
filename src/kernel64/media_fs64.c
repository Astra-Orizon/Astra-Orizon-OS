
#include "../drivers/astra_nvme.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

extern int model_disk_init(void);
extern u64 model_disk_size(void);
extern int model_disk_read(u64,void *,unsigned);

static u8 data[4096]
    __attribute__((aligned(4096)));

static u64 cached_lba;
static int cache_valid;

static int init(void)
{
    cache_valid=0;
    return model_disk_init();
}

static u32 le32(const u8 *p)
{
    return (u32)p[0] |
           ((u32)p[1]<<8) |
           ((u32)p[2]<<16) |
           ((u32)p[3]<<24);
}

static int readsector(u64 lba)
{
    if(lba>=model_disk_size()/512)
        return 0;

    if(cache_valid && cached_lba==lba)
        return 1;

    cache_valid=0;

    if(!model_disk_read(lba,data,1))
        return 0;

    cached_lba=lba;
    cache_valid=1;

    return 1;
}

#define FAT_START 2097152ULL
#define FAT_LENGTH 67108864ULL

static u32 fat_reserved, fat_size, fat_count;
static u32 fat_spc, fat_root, fat_clusters;
static u64 fat_base;
static u64 fat_total;

static u16 fat_le16(const u8 *p){
    return (u16)p[0] | ((u16)p[1]<<8);
}

static int fat_read(u64 relative){
    if(relative >= FAT_LENGTH ||
       (fat_total && relative >= fat_total))
        return 0;
    return readsector(FAT_START + relative);
}

static int aevum_fat_mount(void){
    fat_total=0;

    if(FAT_START>=model_disk_size()/512)
        return 0;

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

    if(total>model_disk_size()/512-FAT_START)
        return 0;

    fat_total=total;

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

/* Read-only binary FAT32 media access. */

static u32 video_size;
static u32 video_clusters[131072];
static u32 video_cluster_count;

unsigned int aevum_video_open(void)
{
    static const char name[11] = "A-INTRO MP4";
    static const char alternate[11] = "RICKROLLMP4";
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

                if (k != 11) {
                    k=0;

                    while(k<11 && e[k]==alternate[k])
                        k++;

                    if(k!=11)
                        continue;
                }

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

    if (needed > 131072)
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


/* General native read-only file access. */

#include <stddef.h>
#include <stdlib.h>

int aevum_file_read64(const char *path,
                     unsigned char **buffer,
                     size_t *length)
{
    *buffer=0;
    *length=0;

    if(!path || !*path)return -1;

    if(!init() || !aevum_fat_mount())
        return -2;

    u32 directory=fat_root;
    aevum_file_entry item;

    while(*path=='/')path++;

    for(;;){
        char name[13];
        unsigned n=0;

        while(*path && *path!='/'){
            if(n>=12)return -1;
            name[n++]=*path++;
        }

        if(!n)return -1;
        name[n]=0;

        if(files_scan(directory,name,&item,1)!=1)
            return -1;

        while(*path=='/')path++;

        if(!*path)break;

        if(!item.directory)return -1;
        directory=item.cluster;
    }

    if(item.directory)return -1;

    /* Bound script allocations to 8 MiB. */
    if(item.size>8U*1024U*1024U)
        return -3;

    unsigned char *result=malloc((size_t)item.size+1);

    if(!result)return -3;

    u32 remaining=item.size;
    u32 cluster=item.cluster;
    u32 steps=0;
    size_t offset=0;

    while(remaining){
        if(!fat_valid(cluster) ||
           ++steps>fat_clusters)
            goto failed;

        for(u32 j=0;j<fat_spc && remaining;j++){
            if(!fat_read(fat_cluster_sector(cluster)+j))
                goto failed;

            unsigned n=remaining>512?512:remaining;

            for(unsigned k=0;k<n;k++)
                result[offset++]=data[k];

            remaining-=n;
        }

        if(remaining)
            cluster=fat_next(cluster);
    }

    result[offset]=0;
    *buffer=result;
    *length=offset;

    return 0;

failed:
    free(result);
    return -2;
}

#include "aevum_ioabi.h"
#include <errno.h>
#include <string.h>
static uint64_t fat_timestamp64(unsigned date,unsigned time)
{
    unsigned y=1980+(date>>9),m=(date>>5)&15,d=date&31;
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned leap=(y%4==0&&(y%100!=0||y%400==0));
    if(m<1||m>12||d<1||d>days[m-1]+(m==2&&leap))return 0;
    uint64_t n=0;
    for(unsigned a=1970;a<y;a++)n+=365+(a%4==0&&(a%100!=0||a%400==0));
    for(unsigned a=1;a<m;a++)n+=days[a-1]+(a==2&&leap);
    return (n+d-1)*86400+(time>>11)*3600+((time>>5)&63)*60+(time&31)*2;
}
static int fat_metadata_scan64(u32 directory,const char *name,aev_stat_wire *st,u32 *next)
{
    for(u32 step=0;step<fat_clusters;step++){
        if(!fat_valid(directory))return -EIO;
        for(u32 j=0;j<fat_spc;j++){
            u64 sector=fat_cluster_sector(directory)+j;
            if(!fat_read(sector))return -EIO;
            for(unsigned i=0;i<512;i+=32){
                const u8 *e=data+i;
                if(!e[0])return -ENOENT;
                if(e[0]==0xe5||e[11]==0x0f||(e[11]&8)||e[0]=='.')continue;
                char shortname[13];fat_name(e,shortname);
                if(!fat_equal(shortname,name))continue;
                memset(st,0,sizeof(*st));
                st->inode=sector*16+i/32+2;
                st->size=le32(e+28);st->nlink=1;
                st->mode=(e[11]&16)?AEV_DIR|0555:AEV_REG|0444;
                unsigned len=strlen(shortname);
                if(!(e[11]&16)&&len>=4&&fat_equal(shortname+len-4,".AEV"))st->mode|=0111;
                if(e[11]&16)st->size=(uint64_t)fat_spc*512;
                uint64_t unit=(uint64_t)fat_spc*512;
                st->blocks=((st->size+unit-1)/unit)*fat_spc;
                st->mtime=fat_timestamp64(fat_le16(e+24),fat_le16(e+22));
                st->ctime=fat_timestamp64(fat_le16(e+16),fat_le16(e+14));
                st->atime=fat_timestamp64(fat_le16(e+18),0);
                *next=(((u32)fat_le16(e+20)<<16)|fat_le16(e+26))&0x0fffffff;
                return 0;
            }
        }
        directory=fat_next(directory);
        if(directory>=0x0ffffff8)return -ENOENT;
    }
    return -EIO;
}
int aevum_file_stat64(const char *path,aev_stat_wire *st)
{
    if(!path||!*path)return -ENOENT;
    if(!init()||!aevum_fat_mount())return -EIO;
    u32 directory=fat_root;
    while(*path=='/')path++;
    if(!*path){memset(st,0,sizeof(*st));st->inode=1;st->mode=AEV_DIR|0555;st->nlink=1;st->size=(uint64_t)fat_spc*512;st->blocks=fat_spc;return 0;}
    for(;;){
        char name[13];unsigned n=0;
        while(*path&&*path!='/'){if(n>=12)return -ENAMETOOLONG;name[n++]=*path++;}
        name[n]=0;
        u32 next=0;int rc=fat_metadata_scan64(directory,name,st,&next);
        if(rc)return rc;
        if(!*path)return 0;
        while(*path=='/')path++;
        if((st->mode&0170000)!=AEV_DIR)return -ENOTDIR;
        if(!*path)return 0;
        directory=next;
    }
}

#include "aevum_stage4.h"
/* Cookie is a raw directory slot index, including skipped FAT entries.
 * The volume is read-only and short names are the existing namespace. */
int aevum_file_dirnext64(const char *path,uint64_t cookie,aev_dir_wire *out)
{
    if(!path||!*path)return -ENOENT;
    if(!init()||!aevum_fat_mount())return -EIO;
    u32 dir=fat_root;
    while(*path=='/')path++;
    while(*path){
        char part[13];unsigned n=0;
        while(*path&&*path!='/'){if(n==12)return -ENAMETOOLONG;part[n++]=*path++;}
        part[n]=0;
        aev_stat_wire st;u32 next=0;
        int rc=fat_metadata_scan64(dir,part,&st,&next);if(rc)return rc;
        if((st.mode&0170000)!=AEV_DIR)return -ENOTDIR;
        dir=next;while(*path=='/')path++;
    }
    uint64_t slot=0;
    for(u32 step=0;step<fat_clusters;step++){
        if(!fat_valid(dir))return -EIO;
        for(u32 j=0;j<fat_spc;j++){
            u64 sector=fat_cluster_sector(dir)+j;
            if(!fat_read(sector))return -EIO;
            for(unsigned i=0;i<512;i+=32,slot++){
                const u8 *e=data+i;
                if(!e[0])return 0;
                if(slot<cookie||e[0]==0xe5||e[11]==0x0f||(e[11]&8))continue;
                memset(out,0,sizeof(*out));
                out->next=slot+1;out->inode=sector*16+i/32+2;
                out->type=(e[11]&16)?4:8;fat_name(e,out->name);
                return 1;
            }
        }
        dir=fat_next(dir);
        if(dir>=0x0ffffff8)return 0;
    }
    return -EIO;
}
