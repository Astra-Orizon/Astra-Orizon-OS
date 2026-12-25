typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long long u64;

static u64 sectors;

static void outb(u16 port,u8 value)
{
    __asm__ volatile("outb %0,%1"
        ::"a"(value),"Nd"(port));
}

static u8 inb(u16 port)
{
    u8 value;
    __asm__ volatile("inb %1,%0"
        :"=a"(value):"Nd"(port));
    return value;
}

static void delay(void)
{
    for(int i=0;i<4;i++)
        inb(0x3f6);
}

static int wait_status(int drq)
{
    for(unsigned i=0;i<20000000;i++){
        u8 s=inb(0x1f7);

        if(s==0xff || s==0)
            return 0;

        if(s&0x80)
            continue;

        if(s&0x21)
            return 0;

        if(!drq || (s&8))
            return 1;

        __asm__ volatile("pause");
    }

    return 0;
}

static void read_words(void *dst,unsigned count)
{
    __asm__ volatile(
        "cld; rep insw"
        :"+D"(dst),"+c"(count)
        :"d"((u16)0x1f0)
        :"memory");
}

int model_disk_init(void)
{
    u16 identify[256];

    outb(0x3f6,2);
    outb(0x1f6,0xa0);
    delay();

    outb(0x1f2,0);
    outb(0x1f3,0);
    outb(0x1f4,0);
    outb(0x1f5,0);
    outb(0x1f7,0xec);

    delay();

    if(!wait_status(1))
        return 0;

    read_words(identify,256);

    if(!(identify[83]&(1u<<10)))
        return 0;

    sectors=(u64)identify[100]
        |((u64)identify[101]<<16)
        |((u64)identify[102]<<32)
        |((u64)identify[103]<<48);

    return sectors!=0;
}

u64 model_disk_size(void)
{
    return sectors*512ULL;
}

int model_disk_read(u64 lba,void *destination,
                    unsigned count)
{
    if(!count || count>65535 ||
       lba>=sectors || count>sectors-lba)
        return 0;

    if(!wait_status(0))
        return 0;

    outb(0x1f6,0x40);
    delay();

    outb(0x1f2,count>>8);
    outb(0x1f3,lba>>24);
    outb(0x1f4,lba>>32);
    outb(0x1f5,lba>>40);

    outb(0x1f2,count);
    outb(0x1f3,lba);
    outb(0x1f4,lba>>8);
    outb(0x1f5,lba>>16);

    outb(0x1f7,0x24);

    u8 *dst=destination;

    for(unsigned i=0;i<count;i++){
        delay();

        if(!wait_status(1))
            return 0;

        read_words(dst,256);
        dst+=512;
    }

    delay();

    return wait_status(0);
}
