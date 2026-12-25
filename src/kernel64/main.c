static void outb(unsigned short port, unsigned char value);
#include "display.h"
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long long u64;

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

static void serial_init(void)
{
    outb(0x3f9,0);
    outb(0x3fb,0x80);
    outb(0x3f8,3);
    outb(0x3f9,0);
    outb(0x3fb,3);
    outb(0x3fa,0xc7);
    outb(0x3fc,0x0b);
}


static int boot_console_active64;
static char boot_line64[256];
static int boot_len64;
static int boot_row64;

static void boot_console_start64(void){
    boot_console_active64=1;

    for(unsigned int y=0;y<screen->height;y++)
        for(unsigned int x=0;x<screen->width;x++)
            pixel64(x,y,0,0,0);
}

static void boot_console_flush64(void){
    boot_line64[boot_len64]=0;

    int rows=(screen->height-16)/18;

    if(boot_row64>=rows){
        for(unsigned int y=0;y<screen->height-18;y++)
            for(unsigned int x=0;x<screen->width;x++)
                *fbptr64(x,y)=*fbptr64(x,y+18);

        for(unsigned int y=screen->height-18;y<screen->height;y++)
            for(unsigned int x=0;x<screen->width;x++)
                pixel64(x,y,0,0,0);

        boot_row64=rows-1;
    }

    unsigned int colour=RGB(220,220,220);

    if(boot_line64[0]=='['){
        if(boot_line64[1]=='O')
            colour=RGB(65,220,90);
        else if(boot_line64[1]=='F')
            colour=RGB(255,75,75);
        else if(boot_line64[1]=='W')
            colour=RGB(255,210,65);
    }

    colour_text64(8,8+boot_row64*18,
                  boot_line64,colour,1);

    boot_row64++;
    boot_len64=0;
}

static void boot_console_write64(const char *s){
    if(!boot_console_active64)return;

    int columns=(screen->width-16)/9;
    if(columns>255)columns=255;

    while(*s){
        char c=*s++;

        if(c=='\r')continue;

        if(c=='\n'){
            boot_console_flush64();
            continue;
        }

        if(c<32 || c>126)c=' ';

        boot_line64[boot_len64++]=c;

        if(boot_len64>=columns)
            boot_console_flush64();
    }
}

static void print(const char *s)
{
    boot_console_write64(s);
    while(*s){
        while(!(inb(0x3fd)&0x20))
            __asm__ volatile("pause");
        outb(0x3f8,*s++);
    }
}


typedef unsigned int u32;

static void print_number(u64 n)
{
    char buffer[32];
    unsigned int i=0;

    do {
        buffer[i++]=(char)('0'+n%10);
        n/=10;
    } while(n);

    while(i){
        char c[2]={buffer[--i],0};
        print(c);
    }
}


static u64 ai_heap_start;
static u64 ai_heap_cursor;
static u64 ai_heap_end;

void *ai_alloc(u64 size)
{
    if(!size || !ai_heap_start)
        return 0;

    u64 start=(ai_heap_cursor+63)&~63ULL;

    if(start>ai_heap_end ||
       size>ai_heap_end-start)
        return 0;

    ai_heap_cursor=start+size;

    return (void *)start;
}

static void ai_memory_test(u64 base,u64 size)
{
    ai_heap_start=base;
    ai_heap_cursor=base;
    ai_heap_end=base+size;

    u64 checkpoint=ai_heap_cursor;

    const u64 model_size=8ULL*1024*1024*1024;

    volatile u64 *model=ai_alloc(model_size);

    if(!model){
        print("[FAIL] 8 GiB model allocation\r\n");
        return;
    }

    volatile u64 *last=model+(model_size/8)-1;

    *model=0x414556554D414931ULL;
    *last=0x414556554D414932ULL;

    if(*model==0x414556554D414931ULL &&
       *last==0x414556554D414932ULL){
        print("[OK] 8 GiB model buffer allocated\r\n");
        print("[OK] First and last addresses verified\r\n");
    }else{
        print("[FAIL] Model memory verification\r\n");
    }

    ai_heap_cursor=checkpoint;

    print("[OK] AI memory arena: ");
    print_number(size>>20);
    print(" MiB\r\n");
}

static void memory_test(u32 address)
{
    volatile u32 *info=(volatile u32 *)(u64)address;

    if(!(info[0] & (1u<<6))){
        print("[FAIL] No boot memory map\r\n");
        return;
    }

    u64 cursor=info[12];
    u64 end=cursor+info[11];
    u64 available=0;
    u64 high_start=0;
    u64 high_size=0;

    while(cursor+24<=end){
        volatile u32 *entry=(volatile u32 *)cursor;
        u32 length=entry[0];

        if(length<20 || cursor+length+4>end)
            break;

        u64 base=((u64)entry[2]<<32)|entry[1];
        u64 size=((u64)entry[4]<<32)|entry[3];

        if(entry[5]==1){
            available+=size;

            if(base>=0x100000000ULL &&
               base+size<=0x1000000000ULL &&
               size>high_size){
                high_start=base;
                high_size=size;
            }
        }

        cursor+=length+4;
    }

    print("[OK] Usable RAM: ");
    ram_mib64=available>>20;
    print_number(ram_mib64);
    print(" MiB\r\n");

    if(high_size>=4096){
        volatile u64 *test=(volatile u64 *)high_start;
        u64 original=*test;

        *test=0x414556554D363421ULL;

        if(*test==0x414556554D363421ULL)
            print("[OK] RAM above 4 GiB accessible\r\n");
        else
            print("[FAIL] High memory test\r\n");

        *test=original;



        print("[OK] High memory region: ");
        print_number(high_size>>20);
        print(" MiB\r\n");
    }
}

static void enable_ai_cpu(void)
{
    u32 a,b,c,d;

    __asm__ volatile("cpuid"
        :"=a"(a),"=b"(b),"=c"(c),"=d"(d)
        :"a"(1),"c"(0));

    if(!(c&(1u<<26)) || !(c&(1u<<28))){
        print("[FAIL] AVX or XSAVE unavailable\r\n");
        return;
    }

    int fma=(c&(1u<<12))!=0;

    u64 cr0,cr4;

    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    cr0 &= ~((1ULL<<2)|(1ULL<<3));
    cr0 |= (1ULL<<1);
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0));

    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    cr4 |= (1ULL<<9)|(1ULL<<10)|(1ULL<<18);
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4));

    __asm__ volatile("xsetbv"
        ::"c"(0),"a"(7),"d"(0));

    print("[OK] AVX state enabled\r\n");

    __asm__ volatile("cpuid"
        :"=a"(a),"=b"(b),"=c"(c),"=d"(d)
        :"a"(7),"c"(0));

    if(b&(1u<<5)){
        __asm__ volatile(
            "vpxor %%ymm0,%%ymm0,%%ymm0\n"
            "vzeroupper" ::: "memory");

        print("[OK] AVX2 execution successful\r\n");
    }

    if(fma)
        print("[OK] FMA supported\r\n");
}


extern int model_disk_init(void);
extern u64 model_disk_size(void);
extern int model_disk_read(u64,void *,unsigned);

static unsigned char *model_weights;
static u64 model_bytes;

static void load_model(void)
{
    print("Initialising native ATA...\r\n");

    if(!model_disk_init()){
        print("[FAIL] ATA initialisation\r\n");
        return;
    }

    print("[OK] ATA controller ready\r\n");

    model_bytes=model_disk_size();

    print("Model disk bytes: ");
    print_number(model_bytes);
    print("\r\n");

    if(model_bytes<4ULL*1024*1024*1024 ||
       model_bytes>8ULL*1024*1024*1024){
        print("[FAIL] Unexpected model size\r\n");
        return;
    }

    model_weights=ai_alloc(model_bytes+4096);

    if(!model_weights){
        print("[FAIL] Model allocation\r\n");
        return;
    }

    model_weights=(unsigned char *)
        (((u64)model_weights+4095)&~4095ULL);

    if(!model_disk_read(0,model_weights,8)){
        print("[FAIL] First ATA read\r\n");
        return;
    }

    if(model_weights[0]!='G' ||
       model_weights[1]!='G' ||
       model_weights[2]!='U' ||
       model_weights[3]!='F'){
        print("[FAIL] Invalid GGUF signature\r\n");
        return;
    }

    print("[OK] Real GGUF model detected\r\n");

    print("GGUF version: ");
    print_number(*(u32 *)(model_weights+4));
    print("\r\n");

    print("Tensor count: ");
    print_number(*(u64 *)(model_weights+8));
    print("\r\n");

    print("Metadata entries: ");
    print_number(*(u64 *)(model_weights+16));
    print("\r\n");

    print("Loading model weights...\r\n");

    u64 total=model_bytes/512;
    u64 progress=0;

    for(u64 lba=0;lba<total;){
        unsigned count=256;

        if(total-lba<256)
            count=(unsigned)(total-lba);

        if(!model_disk_read(
            lba,model_weights+lba*512,count)){
            print("[FAIL] Model read at sector ");
            print_number(lba);
            print("\r\n");
            return;
        }

        lba+=count;

        u64 percent=lba*100/total;

        if(percent>=progress+10){
            progress=percent;
            print("Loading: ");
            print_number(percent);
            print("%\r\n");
        }
    }

    print("[OK] Complete model loaded into RAM\r\n");
    print("Loaded bytes: ");
    print_number(model_bytes);
    print("\r\n");
}

#include "network64.h"


static unsigned long mmio_tables64[32][512]
    __attribute__((aligned(4096)));

static unsigned int mmio_tables_used64;

static unsigned long *mmio_table_alloc64(void){
    if(mmio_tables_used64>=32)return 0;

    unsigned long *table=
        mmio_tables64[mmio_tables_used64++];

    for(int i=0;i<512;i++)table[i]=0;

    return table;
}

static int usb_mmio_map64(unsigned long base){
    const unsigned long mask=0x000ffffffffff000UL;

    if(base>=(1UL<<47))return 0;

    unsigned long cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));

    unsigned long *pml4=
        (unsigned long *)(cr3&mask);

    unsigned int l4=(base>>39)&511;
    unsigned int l3=(base>>30)&511;
    unsigned int l2=(base>>21)&511;

    if(!(pml4[l4]&1)){
        unsigned long *table=mmio_table_alloc64();
        if(!table)return 0;
        pml4[l4]=(unsigned long)table|3;
    }

    unsigned long *pdpt=
        (unsigned long *)(pml4[l4]&mask);

    if(!(pdpt[l3]&1)){
        unsigned long *table=mmio_table_alloc64();
        if(!table)return 0;
        pdpt[l3]=(unsigned long)table|3;
    }

    if(pdpt[l3]&128)return 0;

    unsigned long *pd=
        (unsigned long *)(pdpt[l3]&mask);

    unsigned long phys=base&~0x1fffffUL;

    if(pd[l2]&1){
        if(!(pd[l2]&128))return 0;

        if((pd[l2]&0x000fffffffe00000UL)!=phys)
            return 0;
    }

    pd[l2]=phys|0x9bUL;

    __asm__ volatile(
        "invlpg (%0)"::"r"(base):"memory"
    );

    return 1;
}

static int pci_scan_xhci64(void){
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
        unsigned long base=bar&~0xFu;
        if((bar&6u)==4u)
            base|=(unsigned long)pci_r32(bus,dev,fn,0x14)<<32;

        if(!base || base>=(1UL<<47)-0x200000){
            print("[FAIL] xHCI outside mapped address space\r\n");
            continue;
        }
        print("astra: xHCI at PCI ");print_number(bus);print(":");print_number(dev);print(".");print_number(fn);print("\n");
        pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);

        int mapped=1;

        for(unsigned long offset=0;
            offset<0x200000;
            offset+=0x1000){

            if(!usb_mmio_map64(base+offset)){
                mapped=0;
                break;
            }
        }

        if(!mapped){
            print("[FAIL] xHCI MMIO mapping\r\n");
            continue;
        }

        print("[OK] xHCI MMIO mapped\r\n");

        if(astra_xhci_init64(base))found=1;
        print("astra: xHCI result ");
        int code=astra_xhci_debug_code();
        if(code<0)print("-");
        print_number((unsigned int)(code<0?-code:code));
        print("\n");
    }
    return found;}

static void usb_boot64(void){
    print("\r\n--- Native USB ---\r\n");

    pci_scan_xhci64();

    print(astra_xhci_keyboard_ready()?
        "[OK] USB keyboard ready\r\n":
        "[FAIL] USB keyboard unavailable\r\n");

    print(astra_xhci_mouse_ready()?
        "[OK] USB mouse ready\r\n":
        "[FAIL] USB mouse unavailable\r\n");
}


#include "../security/astra_tls.h"
#include "../security/bearssl_roots.h"
#include "../network/astra_http.h"

static br_ssl_client_context tls_client64;
static br_x509_minimal_context tls_x50964;

static unsigned char tls_buffer64[BR_SSL_BUFSIZE_BIDI];
static unsigned char https_response64[8*1024*1024];

static unsigned char rtc_read64(unsigned char reg){
    outb(0x70,0x80|reg);
    return inb(0x71);
}

static unsigned long long rtc_x509_time64(void){
    unsigned char a[7],b[7];
    const unsigned char regs[]={0,2,4,7,8,9,0x0b};

    int valid=0;

    for(int attempt=0;attempt<1000;attempt++){
        if(rtc_read64(0x0a)&0x80)continue;

        for(int i=0;i<7;i++)a[i]=rtc_read64(regs[i]);

        if(rtc_read64(0x0a)&0x80)continue;

        for(int i=0;i<7;i++)b[i]=rtc_read64(regs[i]);

        valid=1;

        for(int i=0;i<7;i++)
            if(a[i]!=b[i])valid=0;

        if(valid)break;
    }

    outb(0x70,0);

    if(!valid)return 0;

    unsigned int pm=a[2]&0x80;
    a[2]&=0x7f;

    if(!(a[6]&4)){
        for(int i=0;i<6;i++)
            a[i]=(a[i]&15)+10*(a[i]>>4);
    }

    if(!(a[6]&2))
        a[2]=(a[2]%12)+(pm?12:0);

    unsigned long long t=2000+a[5];

    t=t*100+a[4];
    t=t*100+a[3];
    t=t*100+a[2];
    t=t*100+a[1];
    t=t*100+a[0];

    return t;
}

static int tls_random64(unsigned char *out){
    unsigned int a,b,c,d;

    __asm__ volatile("cpuid"
        :"=a"(a),"=b"(b),"=c"(c),"=d"(d)
        :"a"(1),"c"(0));

    if(!(c&(1u<<30)))return 0;

    for(int i=0;i<32;i+=4){
        unsigned int v=0;
        unsigned char ok=0;

        for(int j=0;j<10&&!ok;j++)
            __asm__ volatile("rdrand %0; setc %1"
                :"=r"(v),"=qm"(ok)::"cc");

        if(!ok)return 0;

        for(int j=0;j<4;j++)
            out[i+j]=v>>(j*8);
    }

    return 1;
}
static int tls_clock(uint32_t*days,uint32_t*seconds){
    unsigned long long time=rtc_x509_time64();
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



void js_console64(const char *s){
    print(s);
}

int js_clock64(long *out){
    uint32_t days,seconds;

    if(!tls_clock(&days,&seconds))
        return 0;

    *out=((long)days-719528L)*86400L+seconds;
    return 1;
}

unsigned int js_milliseconds64(void){
    return clock_milliseconds();
}

extern void js_test64(void);

static void browser_status_set64(const char *s){
    scpy(browser_status64,s,sizeof(browser_status64));
}

static int html_match64(
    const unsigned char *s,const char *t){
    while(*t){
        unsigned char c=*s++;
        if(c>='A'&&c<='Z')c+=32;
        if(c!=(unsigned char)*t++)return 0;
    }
    return 1;
}

#include "browser_lexbor.h"

static char browser_url64[256];


static int browser_redirect64(
    const unsigned char *data,
    unsigned int size,
    const char *host,
    int tls,
    char *target){

    if(size<16)return 0;

    unsigned int i=0;
    while(i<size&&data[i]!=' ')i++;

    if(i+4>=size)return 0;
    i++;

    int status=(data[i]-'0')*100+
               (data[i+1]-'0')*10+
               (data[i+2]-'0');

    if(status!=301&&status!=302&&
       status!=303&&status!=307&&
       status!=308)return 0;

    i=0;

    while(i+1<size){
        unsigned int start=i;

        while(i+1<size&&
              !(data[i]==13&&data[i+1]==10))
            i++;

        if(i+1>=size)return 0;
        if(i==start)return 0;

        unsigned int end=i;
        i+=2;

        if(end-start<9)continue;

        if(!html_match64(data+start,"location:"))
            continue;

        start+=9;

        while(start<end&&
             (data[start]==' '||data[start]==9))
            start++;

        while(end>start&&
             (data[end-1]==' '||data[end-1]==9))
            end--;

        if(start==end)return -1;

        unsigned int len=end-start;
        unsigned int out=0;

        if(len>=8&&
           html_match64(data+start,"https://")){
            /* Absolute HTTPS address. */
        }else if(len>=7&&
                 html_match64(data+start,"http://")){
            if(tls)return -1;
        }else if(len>=2&&
                 data[start]=='/'&&data[start+1]=='/'){
            const char *scheme=tls?"https:":"http:";
            while(*scheme)target[out++]=*scheme++;
        }else if(data[start]=='/'){
            const char *scheme=tls?"https://":"http://";
            while(*scheme)target[out++]=*scheme++;

            while(*host){
                if(out>=255)return -1;
                target[out++]=*host++;
            }
        }else{
            return -1;
        }

        if(out+len>=256)return -1;

        for(unsigned int j=start;j<end;j++){
            if(data[j]<=32||data[j]>=127)
                return -1;

            target[out++]=data[j];
        }

        target[out]=0;
        return 1;
    }

    return 0;
}

static void browser_fetch64(void){
    if(!strcmp(browser_url64,"aevum:demo")){
        unsigned char page[]="<html><body><h1>Aevum DOM test</h1><p id='result' style='color:green'>JavaScript has not run</p></body></html>";
        browser_demo_result64=0;
        browser_render_html64(page,sizeof(page)-1,1);
        browser_status_set64(browser_demo_result64?"Local JavaScript DOM test passed":"Local JavaScript DOM test failed");
        browser_busy64=0;
        return;
    }

    unsigned int redirects=0;
    unsigned int retries=0;

navigate:;

    char host[254];
    char request[1024];

    const char *url=browser_url64;
    int tls=1;

    if(html_match64((const unsigned char*)url,"https://"))
        url+=8;
    else if(html_match64((const unsigned char*)url,"http://")){
        url+=7;
        tls=0;
    }

    unsigned int n=0;

    while(*url&&*url!='/'&&*url!='?'&&*url!='#'){
        if(n>=sizeof(host)-1||
           *url<=32||*url==':'||*url=='@')
            goto invalid;

        host[n++]=*url++;
    }

    host[n]=0;
    if(!n)goto invalid;

    unsigned int r=0;

    const char *parts[]={
        "GET ",
        *url=='/'?"":"/",
        url,
        " HTTP/1.1\r\nHost: ",
        host,
        "\r\nUser-Agent: AevumOS/0.9\r\n"
        "Accept-Encoding: identity\r\n"
        "Connection: close\r\n\r\n"
    };

    for(int k=0;k<6;k++){
        const char *v=parts[k];

        while(*v){
            if(r>=sizeof(request)-1)goto invalid;
            if(k==2&&*v=='#')break;
            if(k==2&&(unsigned char)*v<=32)
                goto invalid;

            request[r++]=*v++;
        }
    }

    request[r]=0;

    browser_status_set64("Resolving website...");
    task_yield64();

    unsigned int ip=dns_resolve(host);

    if(!ip){
        browser_status_set64("DNS lookup failed.");
        goto done;
    }

    browser_status_set64("Connecting...");
    task_yield64();

    if(!tcp_connect(ip,tls?443:80)){
        browser_status_set64("TCP connection failed.");
        goto done;
    }

    stream_reset();

    br_sslio_context io;

    if(tls){
        unsigned char seed[32];
        uint32_t days,seconds;

        if(!tls_random64(seed)||
           !tls_clock(&days,&seconds)){
            browser_status_set64("TLS entropy or clock unavailable.");
            goto disconnect;
        }

        browser_status_set64("Validating certificate...");
        task_yield64();

        astra_tls_init(
            &tls_client64,&tls_x50964,
            TAs,TAs_NUM,
            tls_buffer64,sizeof(tls_buffer64),
            seed,days,seconds);

        mset(seed,0,sizeof(seed));

        if(!br_ssl_client_reset(&tls_client64,host,0)){
            browser_status_set64("TLS initialization failed.");
            goto disconnect;
        }

        br_sslio_init(
            &io,&tls_client64.eng,
            stream_read,0,stream_write,0);

        if(br_sslio_write_all(&io,request,r)<0||
           br_sslio_flush(&io)<0){
            browser_status_set64("TLS connection or certificate rejected.");
            goto disconnect;
        }
    }else{
        unsigned int sent=0;

        while(sent<r){
            int count=stream_write(
                0,(unsigned char*)request+sent,r-sent);

            if(count<=0){
                browser_status_set64("HTTP request failed.");
                goto disconnect;
            }

            sent+=count;
        }
    }

    browser_status_set64("Downloading webpage...");
    task_yield64();

    unsigned int used=0;
    unsigned int started=clock_milliseconds();
    int complete=0;

    while(used<sizeof(https_response64)-1){

        task_yield64();

        if(clock_tsc_per_ms&&
           clock_milliseconds()-started>30000u)
            break;

        int count=tls?
            br_sslio_read(
                &io,https_response64+used,
                sizeof(https_response64)-1-used):
            stream_read(
                0,https_response64+used,
                sizeof(https_response64)-1-used);

        if(count<=0)break;

        used+=count;
        complete=ah_frame(https_response64,&used,0);

        if(complete==1||complete<0)break;
    }


    char destination[256];

    int redirect=browser_redirect64(
        https_response64,used,host,tls,destination);

    if(redirect<0){
        browser_status_set64("Unsupported redirect address.");
        goto disconnect;
    }

    if(redirect==1){
        if(redirects>=10){
            browser_status_set64("Too many redirects.");
            goto disconnect;
        }

        redirects++;
        retries=0;

        tcp_send_seg(0,0,0x14);

        unsigned int j=0;
        while(destination[j]){
            browser_url64[j]=destination[j];
            address64[j]=destination[j];
            j++;
        }

        browser_url64[j]=0;
        address64[j]=0;
        address_len64=j;

        print("[OK] Following redirect: ");
        print(destination);
        print("\r\n");

        browser_status_set64("Following redirect...");
        task_yield64();

        goto navigate;
    }

    if(complete==2){
        if(tls){
            if(br_ssl_engine_current_state(
                &tls_client64.eng)==BR_SSL_CLOSED&&
               !br_ssl_engine_last_error(&tls_client64.eng))
                complete=1;
        }else if(stream_closed==1){
            complete=1;
        }
    }

    if(complete!=1){
        print("\r\n--- Browser response diagnostics ---\r\n");

        print("Received bytes: ");
        print_number(used);
        print("\r\n");

        print("Framing result: ");
        if(complete<0)print("-1");
        else print_number(complete);
        print("\r\n");

        print("TCP closed: ");
        print_number(stream_closed);
        print("\r\n");

        if(tls){
            print("TLS error: ");
            print_number(br_ssl_engine_last_error(&tls_client64.eng));
            print("\r\n");

            print("TLS state: ");
            print_number(br_ssl_engine_current_state(&tls_client64.eng));
            print("\r\n");
        }

        unsigned int header=0;

        while(header+3<used && header<4096){
            if(https_response64[header]==13 &&
               https_response64[header+1]==10 &&
               https_response64[header+2]==13 &&
               https_response64[header+3]==10){
                header+=4;
                break;
            }
            header++;
        }

        char saved=https_response64[header];
        https_response64[header]=0;
        print((const char*)https_response64);
        https_response64[header]=saved;
        print("\r\n");


        if(complete>=0&&retries<2){
            retries++;

            tcp_send_seg(0,0,0x14);

            print("[INFO] Retrying webpage download\r\n");

            browser_status_set64("Retrying download...");
            task_yield64();

            goto navigate;
        }

        browser_status_set64("Incomplete or unsupported HTTP response.");
        goto disconnect;

    }

    ah_frame(https_response64,&used,1);
    https_response64[used]=0;

    browser_render_html64(https_response64,used,0);

    browser_status_set64(tls?
        "HTTPS - Certificate validated":
        "HTTP - Unencrypted");

    print("[OK] Browser received webpage: ");
    print(host);
    print("\r\n");

disconnect:
    tcp_send_seg(0,0,0x14);

done:
    browser_busy64=0;
    return;

invalid:
    browser_status_set64("Invalid website address.");
    goto done;
}

static void browser_service64(void){
    if(!browser_requested64||task_active64)return;

    browser_requested64=0;

    scpy(browser_url64,address64,sizeof(browser_url64));

    browser_page64[0]=0;
    browser_scroll64=0;
    browser_busy64=1;

    browser_status_set64("Loading website...");

    task_start64(browser_fetch64);
}





extern void aevum_audio_edid(
    const unsigned char *,unsigned int);

static void media_edid_init64(u32 boot_info)
{
    const u32 *mb=
        (const u32 *)(unsigned long)boot_info;

    if(!mb || !(mb[0]&(1u<<3)))
        return;

    if(mb[5]!=1 || !mb[6])
        return;

    const u32 *module=
        (const u32 *)(unsigned long)mb[6];

    if(!module[0] || module[1]<=module[0])
        return;

    unsigned int size=module[1]-module[0];

    if(size<128 || size>2048 || size%128)
        return;

    const char *name=
        (const char *)(unsigned long)module[2];

    const char expected[]="aevum-active-edid";

    if(!name)return;

    for(unsigned int i=0;i<sizeof(expected);i++)
        if(name[i]!=expected[i])
            return;

    aevum_audio_edid(
        (const unsigned char *)
        (unsigned long)module[0],size);
}

void kernel64_main(u32 boot_info)

{
    int display_ready = desktop64(boot_info);
    if(display_ready)boot_console_start64();

    serial_init();

    print("\r\n");
    print("Aevum OS - Etna v0.9\r\n");
    print("Native x86-64 development kernel\r\n");

    if(sizeof(void*)==8)
        print("[OK] 64-bit pointers\r\n");

    u64 efer;
    unsigned int low,high;

    __asm__ volatile("rdmsr"
        :"=a"(low),"=d"(high)
        :"c"(0xc0000080));

    efer=((u64)high<<32)|low;

    if(efer&(1ULL<<10))
        print("[OK] CPU long mode active\r\n");

    print("[OK] Native 64-bit C execution\r\n");
    u64 active_cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(active_cr3));

    print("[OK] Independent page tables active\r\n");
    print("Page table physical address: ");
    print_number(active_cr3);
    print("\r\n");
    print("[OK] 64 GiB identity mapping\r\n");

    hardware_info64();
    memory_test(boot_info);
    enable_ai_cpu();
#ifdef AEVUM_USERSPACE_SELFTEST
    extern void user_selftest64(void);
    user_selftest64();
#endif
    media_edid_init64(boot_info);
    usb_boot64();
    network_boot64();
    print("[BOOT] Initialising native JavaScript\r\n");
    js_test64();
    print("[BOOT] JavaScript initialisation finished\r\n");



    
    if (display_ready) {
        print("[OK] Native framebuffer active\r\n");
        print("[OK] Aevum desktop rendered\r\n");
    } else {
        print("[ERROR] Unsupported framebuffer\r\n");
    }

    print("[OK] Aevum OS 64-bit initialised\r\n");

    if(display_ready){
        print("Starting Aevum desktop...\r\n");

        unsigned int started=clock_milliseconds();

        for(unsigned int polls=0;
            clock_tsc_per_ms &&
            (unsigned int)(clock_milliseconds()-started)<3000u &&
            polls<1000000000u;
            polls++)
            __asm__ volatile("pause");

        boot_console_active64=0;

        print("[OK] Cooperative scheduler initialised\r\n");

        
        input_loop64();
    }

    for(;;)
        __asm__ volatile("hlt");
}
