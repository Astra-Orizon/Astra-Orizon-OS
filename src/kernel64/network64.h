#include <stddef.h>

#include "../drivers/astra_r8168.h"

static unsigned int my_ip,gw_ip,dns_ip,subnet;
static char net_status[64];

static void outl(unsigned short p,unsigned int v){
    __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p));
}

static unsigned int inl(unsigned short p){
    unsigned int v;
    __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p));
    return v;
}

static void outw(unsigned short p,unsigned short v){
    __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p));
}

static unsigned short inw(unsigned short p){
    unsigned short v;
    __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p));
    return v;
}

static void io_wait(void){
    outb(0x80,0);
}

static void mset(void *p,int v,unsigned long n){
    unsigned char *d=p;
    while(n--)*d++=(unsigned char)v;
}

static void mcpy(void *p,const void *s,unsigned long n){
    unsigned char *d=p;
    const unsigned char *q=s;
    while(n--)*d++=*q++;
}

static void scpy(char *d,const char *s,unsigned int n){
    if(!n)return;
    while(--n && *s)*d++=*s++;
    *d=0;
}

static unsigned int mmio_r32(unsigned int b,unsigned int r){
    return *(volatile unsigned int *)((unsigned long)b+r);
}

static void mmio_w32(unsigned int b,unsigned int r,unsigned int v){
    *(volatile unsigned int *)((unsigned long)b+r)=v;
}

static unsigned long long net_tsc(void){
    unsigned int lo,hi;
    __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
    return ((unsigned long long)hi<<32)|lo;
}

static unsigned long long clock_tsc_per_ms;
static unsigned long long net_epoch;

static void net_clock_init(void){
    unsigned char saved=inb(0x61);
    outb(0x61,saved&~3);
    outb(0x43,0xb0);
    outb(0x42,0x38);
    outb(0x42,0x5d);

    unsigned long long start=net_tsc();
    outb(0x61,(saved&~2)|1);

    unsigned int i;
    for(i=0;i<10000000;i++){
        if(inb(0x61)&32)break;
        __asm__ volatile("pause");
    }

    unsigned long long elapsed=net_tsc()-start;
    outb(0x61,saved);

    if(i<10000000 && elapsed>10000)
        clock_tsc_per_ms=elapsed/20;

    net_epoch=net_tsc();
}

static unsigned int clock_milliseconds(void){
    if(!clock_tsc_per_ms)return 0;
    return (unsigned int)
        ((net_tsc()-net_epoch)/clock_tsc_per_ms);
}

/* Mark the identity-mapped MMIO region uncacheable.
   Current page tables use 2 MiB pages. */
static int net_mmio_map(unsigned int base){
    unsigned long long cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));

    unsigned long long mask=0x000ffffffffff000ULL;

    volatile unsigned long long *pml4=
        (void *)(cr3&mask);

    volatile unsigned long long *pdpt=
        (void *)(pml4[0]&mask);

    unsigned long long entry=pdpt[base>>30];
    if(!(entry&1) || (entry&128))return 0;

    volatile unsigned long long *pd=
        (void *)(entry&mask);

    unsigned int index=(base>>21)&511;
    if(!(pd[index]&1) || !(pd[index]&128))return 0;

    pd[index]|=24ULL;

    __asm__ volatile("invlpg (%0)"::"r"((unsigned long)base):"memory");
    return 1;
}
#define NIC_NONE    0
#define NIC_RTL8139 1
#define NIC_E1000   2
#define NIC_RTL8168 3
static int nic_type=NIC_NONE;
static unsigned int nic_io=0,nic_mm=0;
static unsigned char nic_mac[6];
static unsigned char gw_mac[6]; static int gw_mac_ok=0;
static unsigned char tx_f[1536],rx_f[1536];

#define PCI_ADDR 0xCF8
#define PCI_DATA 0xCFC
static unsigned int pci_r32(unsigned char bus,unsigned char dev,unsigned char fn,unsigned char reg){
    outl(PCI_ADDR,0x80000000|((unsigned int)bus<<16)|((unsigned int)dev<<11)|((unsigned int)fn<<8)|(reg&0xFC));return inl(PCI_DATA);}
static void pci_w32(unsigned char bus,unsigned char dev,unsigned char fn,unsigned char reg,unsigned int v){
    outl(PCI_ADDR,0x80000000|((unsigned int)bus<<16)|((unsigned int)dev<<11)|((unsigned int)fn<<8)|(reg&0xFC));outl(PCI_DATA,v);}
static void pci_enable(unsigned char bus,unsigned char dev,unsigned char fn){
    /* UEFI may leave an unused controller in PCI D3hot. MMIO can still look
     * partly alive there while the USB PHY and its port connection bits stay
     * off, which previously surfaced as xHCI debug 5 on AMD systems. Walk the
     * standard capability list and put the function into D0 first. */
    unsigned int cs=pci_r32(bus,dev,fn,4);
    if(cs&(1u<<20)){
        unsigned int cap=pci_r32(bus,dev,fn,0x34)&0xFCu;
        for(int guard=0;cap>=0x40u&&guard<48;guard++){
            unsigned int head=pci_r32(bus,dev,fn,(unsigned char)cap);
            if((head&0xFFu)==1u){
                unsigned int pm=pci_r32(bus,dev,fn,(unsigned char)(cap+4u));
                if(pm&3u){pci_w32(bus,dev,fn,(unsigned char)(cap+4u),pm&~0x8003u);
                    for(unsigned int wait=0;wait<10000u;wait++)io_wait();}
                break;}
            unsigned int next=(head>>8)&0xFCu;if(!next||next==cap)break;cap=next;}}
    /* Write zeroes to the status half (write-one-to-clear) while enabling
     * memory decoding and bus mastering in the command half. */
    cs=pci_r32(bus,dev,fn,4);pci_w32(bus,dev,fn,4,(cs&0xFFFFu)|7u);}

/* RTL8139 */
#define RTL_RX_RING 65536u
/* 64 KiB rings wrap at the ring boundary, regardless of RCR.WRAP.
 * Keep padding for hardware alignment, but never read it as packet data. */
#define RTL_RX_SIZE (RTL_RX_RING+16u+1536u)
static unsigned char rtl_rx[RTL_RX_SIZE] __attribute__((aligned(256)));
static unsigned int rtl_rxp=0,rtl_txc=0;
static unsigned char rtl_tb[4][1536] __attribute__((aligned(16)));
static int rtl_init(unsigned int io){
    nic_io=io;outb((unsigned short)(io+0x37),0x10);int ready=0;
    for(int t=0;t<200000;t++){if(!(inb((unsigned short)(io+0x37))&0x10)){ready=1;break;}io_wait();}
    if(!ready)return 0;for(int i=0;i<6;i++)nic_mac[i]=inb((unsigned short)(io+i));
    mset(rtl_rx,0,sizeof(rtl_rx));outl((unsigned short)(io+0x30),(unsigned int)(unsigned long)rtl_rx);
    /* 64 KiB receive ring, unlimited DMA burst, accept broadcast/multicast,
     * physical-match and all physical packets. Copy wrapped frames in two parts. */
    outl((unsigned short)(io+0x44),0x1F0Fu);
    outb((unsigned short)(io+0x37),0x0C);outw((unsigned short)(io+0x3C),0);
    outw((unsigned short)(io+0x3E),0xFFFF);rtl_rxp=0;rtl_txc=0;return 1;}
static void rtl_send(unsigned char*b,unsigned int l){
    if(l<60)l=60;if(l>1536)return;
    mcpy(rtl_tb[rtl_txc],b,l);__asm__ volatile("":::"memory");
    outl((unsigned short)(nic_io+0x20+rtl_txc*4),(unsigned int)(unsigned long)rtl_tb[rtl_txc]);
    outl((unsigned short)(nic_io+0x10+rtl_txc*4),l&0x1FFF);
    /* TOK is bit 15. Bit 8, used previously, is only part of packet length. */
    for(int t=0;t<400000;t++){unsigned int tsd=inl((unsigned short)(nic_io+0x10+rtl_txc*4));if(tsd&0x8000u)break;if(tsd&0x40000000u)break;io_wait();}
    rtl_txc=(rtl_txc+1)&3;}
static unsigned short rtl_recv(unsigned char*o,unsigned short ml){
    /* CR.BUFE is authoritative. ISR.RxOK is edge-like and may represent
     * several queued frames; clearing it after one frame used to strand the
     * following TCP response indefinitely. */
    if(inb((unsigned short)(nic_io+0x37))&1)return 0;
    __asm__ volatile("":::"memory");unsigned char*h=rtl_rx+rtl_rxp;
    unsigned short st=(unsigned short)(h[0]|((unsigned short)h[1]<<8));
    unsigned short pl=(unsigned short)(h[2]|((unsigned short)h[3]<<8));
    if(pl<4||pl>1522){outw((unsigned short)(nic_io+0x3E),0xFFFF);return 0;}
    unsigned int next=(rtl_rxp+4u+(unsigned int)pl+3u)&~3u;
    if(next>=RTL_RX_RING)next-=RTL_RX_RING;
    unsigned short dl=(unsigned short)(pl-4);if(dl>ml)dl=ml;
    if(st&1){unsigned int at=(rtl_rxp+4u)&(RTL_RX_RING-1u);unsigned int first=RTL_RX_RING-at;
        if(first>dl)first=dl;mcpy(o,rtl_rx+at,first);if(dl>first)mcpy(o+first,rtl_rx,dl-first);}
    rtl_rxp=next;outw((unsigned short)(nic_io+0x38),(unsigned short)(rtl_rxp-16u));
    outw((unsigned short)(nic_io+0x3E),0x0001);return(st&1)?dl:0;}

/* e1000 */
#define E_NRXD 16
#define E_NTXD 16
#define E_BUF  2048
typedef struct __attribute__((packed)){unsigned long long addr;unsigned short len,ck;unsigned char st,er;unsigned short sp;}e_rxd_t;
typedef struct __attribute__((packed)){unsigned long long addr;unsigned short len;unsigned char cs,cmd,st,css;unsigned short sp;}e_txd_t;
static volatile e_rxd_t e_rxd[E_NRXD] __attribute__((aligned(128)));
static volatile e_txd_t e_txd[E_NTXD] __attribute__((aligned(128)));
static unsigned char e_rxb[E_NRXD][E_BUF],e_txb[E_NTXD][E_BUF];
static int e_rxc=0,e_txc=0;
static int e1000_init(unsigned int mm){
    nic_mm=mm;mmio_w32(mm,0,mmio_r32(mm,0)|0x04000000);
    int ready=0;for(int t=0;t<200000;t++){if(!(mmio_r32(mm,0)&0x04000000)){ready=1;break;}io_wait();}
    if(!ready)return 0;
    unsigned int ral=mmio_r32(mm,0x5400),rah=mmio_r32(mm,0x5404);
    nic_mac[0]=ral&0xFF;nic_mac[1]=(ral>>8)&0xFF;nic_mac[2]=(ral>>16)&0xFF;nic_mac[3]=(ral>>24)&0xFF;nic_mac[4]=rah&0xFF;nic_mac[5]=(rah>>8)&0xFF;
    e_rxc=0;e_txc=0;
    for(int i=0;i<E_NRXD;i++){e_rxd[i].addr=(unsigned long long)(unsigned long)e_rxb[i];e_rxd[i].len=0;e_rxd[i].st=0;}
    mmio_w32(mm,0x2800,(unsigned int)(unsigned long)e_rxd);mmio_w32(mm,0x2804,(unsigned int)((unsigned long)e_rxd>>32));mmio_w32(mm,0x2808,E_NRXD*16);mmio_w32(mm,0x2810,0);mmio_w32(mm,0x2818,E_NRXD-1);mmio_w32(mm,0x0100,0x04008002);
    for(int i=0;i<E_NTXD;i++){e_txd[i].addr=(unsigned long long)(unsigned long)e_txb[i];e_txd[i].len=0;e_txd[i].cmd=0;e_txd[i].st=1;}
    mmio_w32(mm,0x3800,(unsigned int)(unsigned long)e_txd);mmio_w32(mm,0x3804,(unsigned int)((unsigned long)e_txd>>32));mmio_w32(mm,0x3808,E_NTXD*16);mmio_w32(mm,0x3810,0);mmio_w32(mm,0x3818,0);mmio_w32(mm,0x0400,0x4010A);mmio_w32(mm,0x0410,0x00702008);
    return 1;}
static void e1000_send(unsigned char*b,unsigned int l){
    if(l<60)l=60;
    if(l>E_BUF)return;
    mcpy(e_txb[e_txc],b,l);e_txd[e_txc].addr=(unsigned long long)(unsigned long)e_txb[e_txc];e_txd[e_txc].len=(unsigned short)l;e_txd[e_txc].cmd=0x0B;e_txd[e_txc].st=0;
    int sent=e_txc;e_txc=(e_txc+1)%E_NTXD;__asm__ volatile("":::"memory");mmio_w32(nic_mm,0x3818,(unsigned int)e_txc);
    for(int t=0;t<200000;t++){if(e_txd[sent].st&1)break;io_wait();}}
static unsigned short e1000_recv(unsigned char*o,unsigned short ml){
    if(!(e_rxd[e_rxc].st&1)){io_wait();return 0;}
    unsigned short l=e_rxd[e_rxc].len;if(l>ml)l=ml;__asm__ volatile("":::"memory");mcpy(o,e_rxb[e_rxc],l);
    e_rxd[e_rxc].st=0;mmio_w32(nic_mm,0x2818,(unsigned int)e_rxc);e_rxc=(e_rxc+1)%E_NRXD;return l;}
static void nic_send(unsigned char*b,unsigned int l){
    if(nic_type==NIC_RTL8139)rtl_send(b,l);
    else if(nic_type==NIC_E1000)e1000_send(b,l);
    else if(nic_type==NIC_RTL8168)astra_r8168_send(b,l);}

static unsigned int arp_requests_seen=0;
static unsigned int arp_replies_sent=0;
static unsigned int arp_resolved=0;
static unsigned int arp_failed=0;

static void arp_handle_request(
    unsigned char *f, unsigned short n)
{
    if(!my_ip || n<42)return;

    if(f[12]!=8 || f[13]!=6 ||
       f[14]!=0 || f[15]!=1 ||
       f[16]!=8 || f[17]!=0 ||
       f[18]!=6 || f[19]!=4 ||
       f[20]!=0 || f[21]!=1)return;

    unsigned int target=
        ((unsigned int)f[38]<<24)|
        ((unsigned int)f[39]<<16)|
        ((unsigned int)f[40]<<8)|f[41];

    if(target!=my_ip)return;

    arp_requests_seen++;

    unsigned char reply[60];
    mset(reply,0,sizeof(reply));

    mcpy(reply,f+22,6);
    mcpy(reply+6,nic_mac,6);

    reply[12]=8;
    reply[13]=6;
    reply[15]=1;
    reply[16]=8;
    reply[18]=6;
    reply[19]=4;
    reply[21]=2;

    mcpy(reply+22,nic_mac,6);

    reply[28]=my_ip>>24;
    reply[29]=my_ip>>16;
    reply[30]=my_ip>>8;
    reply[31]=my_ip;

    mcpy(reply+32,f+22,6);
    mcpy(reply+38,f+28,4);

    nic_send(reply,sizeof(reply));
    arp_replies_sent++;
}

static unsigned short nic_recv(
    unsigned char *o,unsigned short ml)
{
    unsigned short n=0;

    if(nic_type==NIC_RTL8139)n=rtl_recv(o,ml);
    else if(nic_type==NIC_E1000)n=e1000_recv(o,ml);
    else if(nic_type==NIC_RTL8168)
        n=astra_r8168_recv(o,ml);

    if(n)arp_handle_request(o,n);
    return n;
}

static int pci_scan(void){
    for(unsigned int bus=0;bus<256;bus++)for(unsigned int dev=0;dev<32;dev++)for(unsigned int fn=0;fn<8;fn++){
        unsigned int vd=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0);if(vd==0xFFFFFFFFu)continue;
        unsigned short vid=(unsigned short)vd,did=(unsigned short)(vd>>16);
        if(vid==0x10EC&&did==0x8139){
            pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x10);
            if(!(b&1)||!rtl_init(b&0xFFFC))continue;nic_type=NIC_RTL8139;scpy(net_status,"RTL8139",64);return 1;}
        if(vid==0x10EC&&did==0x8168){
            pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x18);
            if((b&1u)||!(b&~0xFu)||
       ((b&6u)==4u && pci_r32(bus,dev,fn,0x1c))||
       !net_mmio_map(b&~0xFu)||
       !astra_r8168_init(b&~0xFu,nic_mac))continue;nic_type=NIC_RTL8168;scpy(net_status,"RTL8168",64);return 1;}
        if(vid==0x8086){unsigned short cls=(unsigned short)(pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,8)>>16);if(cls!=0x0200)continue;
            if(did==0x100E||did==0x100F||did==0x1010||did==0x1016||did==0x1019||did==0x10C9||did==0x10EA||did==0x1503||did==0x1533){
                pci_enable((unsigned char)bus,(unsigned char)dev,(unsigned char)fn);unsigned int b=pci_r32((unsigned char)bus,(unsigned char)dev,(unsigned char)fn,0x10)&~0xFu;
                if(!b || !net_mmio_map(b) ||
       !net_mmio_map(b+0x1ffffu) ||
       !e1000_init(b))continue;nic_type=NIC_E1000;scpy(net_status,"e1000",64);return 1;}}}
    scpy(net_status,"No NIC",64);return 0;}
static unsigned short ip_cksum(void*d,int l){unsigned char*p=(unsigned char*)d;unsigned int s=0;while(l>1){s+=((unsigned short)p[0]<<8)|p[1];p+=2;l-=2;}if(l)s+=(unsigned short)p[0]<<8;while(s>>16)s=(s&0xFFFF)+(s>>16);return(unsigned short)(~s);}
static unsigned short net_read16(const unsigned char*p){return(unsigned short)(((unsigned short)p[0]<<8)|p[1]);}
static unsigned int net_read32(const unsigned char*p){return((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];}
static int ipv4_view(unsigned char*frame,unsigned int frame_len,unsigned char protocol,
                     unsigned char**ip_out,unsigned char**payload,unsigned int*payload_len){
    if(frame_len<34||frame[12]!=8||frame[13]!=0)return 0;
    unsigned char*ip=frame+14;unsigned int ihl=(ip[0]&0x0F)*4u;
    if((ip[0]>>4)!=4||ihl<20||ihl>frame_len-14||ip[9]!=protocol)return 0;
    unsigned int ip_len=net_read16(ip+2);
    if(ip_len<ihl||ip_len>frame_len-14||(net_read16(ip+6)&0x3FFF))return 0;
    *ip_out=ip;*payload=ip+ihl;*payload_len=ip_len-ihl;return 1;}
static int udp_view(unsigned char*frame,unsigned int frame_len,unsigned short source_port,
                    unsigned short dest_port,unsigned char**data,unsigned int*data_len){
    unsigned char*ip,*udp;unsigned int udp_space;
    if(!ipv4_view(frame,frame_len,17,&ip,&udp,&udp_space)||udp_space<8)return 0;
    unsigned int udp_len=net_read16(udp+4);
    if(net_read16(udp)!=source_port||net_read16(udp+2)!=dest_port||udp_len<8||udp_len>udp_space)return 0;
    *data=udp+8;*data_len=udp_len-8;return 1;}
static int tcp_view(unsigned char*frame,unsigned int frame_len,unsigned int source_ip,
                    unsigned short source_port,unsigned short dest_port,unsigned char**tcp_out,
                    unsigned char**data,unsigned int*data_len){
    unsigned char*ip,*tcp;unsigned int tcp_len;
    if(!ipv4_view(frame,frame_len,6,&ip,&tcp,&tcp_len)||tcp_len<20)return 0;
    if(source_ip&&net_read32(ip+12)!=source_ip)return 0;
    if(net_read16(tcp)!=source_port||net_read16(tcp+2)!=dest_port)return 0;
    unsigned int header_len=(tcp[12]>>4)*4u;
    if(header_len<20||header_len>tcp_len)return 0;
    *tcp_out=tcp;*data=tcp+header_len;*data_len=tcp_len-header_len;return 1;}
static void udp_send(unsigned char*dm,unsigned int dip,unsigned short sp,unsigned short dp2,unsigned char*payload,unsigned short pl){if(pl>1472)return;mset(tx_f,0,1536);mcpy(tx_f,dm,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=0;unsigned char*ip=tx_f+14;ip[0]=0x45;unsigned short tot=(unsigned short)(20+8+pl);ip[2]=tot>>8;ip[3]=tot&0xFF;static unsigned short iid=0x4444;iid++;ip[4]=iid>>8;ip[5]=iid&0xFF;ip[6]=0x40;ip[8]=64;ip[9]=17;ip[12]=(my_ip>>24)&0xFF;ip[13]=(my_ip>>16)&0xFF;ip[14]=(my_ip>>8)&0xFF;ip[15]=my_ip&0xFF;ip[16]=(dip>>24)&0xFF;ip[17]=(dip>>16)&0xFF;ip[18]=(dip>>8)&0xFF;ip[19]=dip&0xFF;unsigned short ic=ip_cksum(ip,20);ip[10]=ic>>8;ip[11]=ic&0xFF;unsigned char*udp=tx_f+34;udp[0]=sp>>8;udp[1]=sp&0xFF;udp[2]=dp2>>8;udp[3]=dp2&0xFF;unsigned short ul=(unsigned short)(8+pl);udp[4]=ul>>8;udp[5]=ul&0xFF;mcpy(udp+8,payload,pl);nic_send(tx_f,(unsigned short)(14+20+8+pl));}
static int arp_resolve_once(unsigned int tip,unsigned char*om){mset(tx_f,0,60);mset(tx_f,0xFF,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=6;tx_f[14]=0;tx_f[15]=1;tx_f[16]=8;tx_f[17]=0;tx_f[18]=6;tx_f[19]=4;tx_f[20]=0;tx_f[21]=1;mcpy(tx_f+22,nic_mac,6);tx_f[28]=(my_ip>>24)&0xFF;tx_f[29]=(my_ip>>16)&0xFF;tx_f[30]=(my_ip>>8)&0xFF;tx_f[31]=my_ip&0xFF;tx_f[38]=(tip>>24)&0xFF;tx_f[39]=(tip>>16)&0xFF;tx_f[40]=(tip>>8)&0xFF;tx_f[41]=tip&0xFF;nic_send(tx_f,60);for(unsigned int started=clock_milliseconds(),polls=0;(polls<4000000u && (!clock_tsc_per_ms || ((unsigned int)(clock_milliseconds()-started)<3000u)));polls++){ task_yield64();unsigned short l=nic_recv(rx_f,1518);if(l<42)continue;if(rx_f[12]!=8||rx_f[13]!=6)continue;if(rx_f[20]!=0||rx_f[21]!=2)continue;unsigned int ri=((unsigned int)rx_f[28]<<24)|((unsigned int)rx_f[29]<<16)|((unsigned int)rx_f[30]<<8)|rx_f[31];if(ri!=tip)continue;mcpy(om,rx_f+6,6);return 1;}return 0;}
static int arp_resolve(unsigned int tip,unsigned char*om){
    if(!tip)return 0;
    for(int attempt=0;attempt<3;attempt++){
        
        if(arp_resolve_once(tip,om)){
            arp_resolved++;
            return 1;
        }

    }
    arp_failed++;
    return 0;
}

static unsigned int dhcp_read32(unsigned char*p){
    return net_read32(p);}

static unsigned int dhcp_make(unsigned char*db,unsigned char msg,unsigned int req_ip,unsigned int server_id){
    mset(db,0,312);
    db[0]=1;db[1]=1;db[2]=6;db[4]=0xAA;db[5]=0xBB;db[6]=0xCC;db[7]=0xDD;
    db[10]=0x80;mcpy(db+28,nic_mac,6);
    db[236]=99;db[237]=130;db[238]=83;db[239]=99;
    unsigned int p=240;
    db[p++]=53;db[p++]=1;db[p++]=msg;
    db[p++]=61;db[p++]=7;db[p++]=1;mcpy(db+p,nic_mac,6);p+=6;
    if(req_ip){db[p++]=50;db[p++]=4;db[p++]=(req_ip>>24)&0xFF;db[p++]=(req_ip>>16)&0xFF;db[p++]=(req_ip>>8)&0xFF;db[p++]=req_ip&0xFF;}
    if(server_id){db[p++]=54;db[p++]=4;db[p++]=(server_id>>24)&0xFF;db[p++]=(server_id>>16)&0xFF;db[p++]=(server_id>>8)&0xFF;db[p++]=server_id&0xFF;}
    db[p++]=55;db[p++]=4;db[p++]=1;db[p++]=3;db[p++]=6;db[p++]=51;
    db[p++]=255;
    return p<300?300:p;}

static int dhcp_wait(unsigned char want,unsigned int*yiaddr,unsigned int*server_id){
    for(unsigned int started=clock_milliseconds(),polls=0;(polls<9000000u && (!clock_tsc_per_ms || ((unsigned int)(clock_milliseconds()-started)<5000u)));polls++){ task_yield64();
        unsigned short rl=nic_recv(rx_f,1518);
        unsigned char*bp;unsigned int payload_len;
        if(!udp_view(rx_f,rl,67,68,&bp,&payload_len)||payload_len<240)continue;
        if(bp[0]!=2||bp[1]!=1||bp[2]!=6||bp[4]!=0xAA||bp[5]!=0xBB||
           bp[6]!=0xCC||bp[7]!=0xDD||bp[236]!=99||bp[237]!=130||
           bp[238]!=83||bp[239]!=99)continue;
        unsigned char msg=0;unsigned int op=240;int valid=1,saw_end=0;
        unsigned int offered=dhcp_read32(bp+16),new_server=*server_id;
        unsigned int new_subnet=subnet,new_gateway=gw_ip,new_dns=dns_ip;
        while(op<payload_len&&bp[op]!=255){
            unsigned char ot=bp[op++];if(ot==0)continue;
            if(op>=payload_len){valid=0;break;}
            unsigned char ol=bp[op++];if((unsigned int)ol>payload_len-op){valid=0;break;}
            if(ot==53&&ol>=1)msg=bp[op];
            else if(ot==1&&ol>=4)new_subnet=dhcp_read32(bp+op);
            else if(ot==3&&ol>=4)new_gateway=dhcp_read32(bp+op);
            else if(ot==6&&ol>=4)new_dns=dhcp_read32(bp+op);
            else if(ot==54&&ol>=4)new_server=dhcp_read32(bp+op);
            op+=ol;}
        if(op<payload_len&&bp[op]==255)saw_end=1;
        if(valid&&saw_end&&msg==want&&offered){
            *yiaddr=offered;*server_id=new_server;
            subnet=new_subnet;gw_ip=new_gateway;dns_ip=new_dns;return 1;}}
    return 0;}

static int dhcp_configure(void){
    unsigned char db[312],bc[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    my_ip=0;gw_ip=0;dns_ip=0;subnet=0;gw_mac_ok=0;
    unsigned int offer=0,server=0,len=0;
    for(int attempt=0;attempt<3&&!offer;attempt++){
        len=dhcp_make(db,1,0,0);udp_send(bc,0xFFFFFFFF,68,67,db,(unsigned short)len);
        if(!dhcp_wait(2,&offer,&server)){offer=0;server=0;}}
    if(!offer)return 0;
    len=dhcp_make(db,3,offer,server);
    unsigned int ack=0;
    for(int attempt=0;attempt<3&&!ack;attempt++){
        udp_send(bc,0xFFFFFFFF,68,67,db,(unsigned short)len);
        if(!dhcp_wait(5,&ack,&server))ack=0;
    }
    if(!ack){
        my_ip=gw_ip=dns_ip=subnet=0;
        gw_mac_ok=0;
        return 0;
    }
    my_ip=ack;
    if(!dns_ip && gw_ip)dns_ip=gw_ip;
    return my_ip!=0;}



static void net_print_ip(unsigned int ip){
    for(int i=24;i>=0;i-=8){
        print_number((ip>>i)&255);
        if(i)print(".");
    }
    print("\r\n");
}


static unsigned int net_strlen(const char *s){
    unsigned int n=0;
    while(s[n])n++;
    return n;
}
#include "../network/astra_dns.h"
#ifndef ASTRA_DNS_PORT
#define ASTRA_DNS_PORT 53
#endif

static int ip_same_subnet(unsigned int a,unsigned int b){
    unsigned int mask=subnet?subnet:0xFFFFFF00u;
    return (a&mask)==(b&mask);}

static unsigned int dns_tcp_query(
    const unsigned char*,unsigned int,
    unsigned int,const char*,char[254]);
static unsigned int dns_query(const char*host,char alias[254]){
    if(!host[0])return 0;
    if(!dns_ip)return 0;
    unsigned char random[4];
    unsigned int a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(1),"c"(0));
    if(!(c&(1u<<30)))return 0;
    unsigned int value=0;
    unsigned char ok=0;
    for(int i=0;i<10&&!ok;i++)
        __asm__ volatile("rdrand %0; setc %1":"=r"(value),"=qm"(ok)::"cc");
    if(!ok)return 0;
    for(int i=0;i<4;i++)random[i]=(value>>(i*8))&255;
    unsigned short query_id=(unsigned short)(((unsigned short)random[0]<<8)|random[1]);
    unsigned short source_port=(unsigned short)(49152u+((((unsigned short)random[2]<<8)|random[3])&0x3FFFu));
    unsigned char pkt[272];mset(pkt,0,sizeof(pkt));pkt[0]=query_id>>8;pkt[1]=query_id&0xFF;pkt[2]=1;pkt[5]=1;
    unsigned int pos=12;const char*p2=host;
    while(*p2){
        const char*dot=p2;while(*dot&&*dot!='.')dot++;
        unsigned int label_len=(unsigned int)(dot-p2);
        if(label_len==0||label_len>63||pos+1+label_len+5>sizeof(pkt))return 0;
        pkt[pos++]=(unsigned char)label_len;
        for(unsigned int i=0;i<label_len;i++)pkt[pos++]=(unsigned char)p2[i];
        p2=dot;if(*p2=='.')p2++;}
    pkt[pos++]=0;pkt[pos++]=0;pkt[pos++]=1;pkt[pos++]=0;pkt[pos++]=1;
    unsigned char dm[6];unsigned int next_hop=dns_ip;
    if(!ip_same_subnet(my_ip,dns_ip))next_hop=gw_ip;
    if(next_hop==gw_ip&&gw_mac_ok)mcpy(dm,gw_mac,6);else if(!arp_resolve(next_hop,dm)){
#ifdef ASTRA_NET_VERBOSE
        serial_puts("astra: DNS ARP failed for ");serial_putn(next_hop);serial_puts("\n");
#endif
        return 0;}
    for(int attempt=0;attempt<3;attempt++){
        udp_send(dm,dns_ip,source_port,ASTRA_DNS_PORT,pkt,(unsigned short)pos);
        for(unsigned int started=clock_milliseconds(),polls=0;(polls<4000000u && (!clock_tsc_per_ms || (unsigned int)(clock_milliseconds()-started)<3000u));polls++){ task_yield64();
            unsigned short rl=nic_recv(rx_f,1518);
            unsigned char*d;unsigned int dns_len;
            if(rl<34||net_read32(rx_f+26)!=dns_ip||!udp_view(rx_f,rl,ASTRA_DNS_PORT,source_port,&d,&dns_len)||dns_len<12)continue;
#ifdef ASTRA_NET_VERBOSE
            serial_puts("astra: DNS reply bytes ");serial_putn(dns_len);serial_puts("\n");
#endif
            unsigned int ip=0;int result=ad_answer(d,dns_len,query_id,host,&ip,alias);
            if(result==1)return ip;
            if(result==2)return 0;
            alias[0]=0;if(result==-1)return dns_tcp_query(pkt,pos,query_id,host,alias);
            /* Ignore unrelated, malformed and transient error replies. */
        }}
    return dns_tcp_query(pkt,pos,query_id,host,alias);}

static unsigned int dns_resolve(const char*host){
    unsigned int literal=ad_ipv4(host);if(literal)return literal;
    char name[254],alias[254];if(net_strlen(host)>253)return 0;scpy(name,host,sizeof(name));
    int len=net_strlen(name);if(len&&name[len-1]=='.')name[len-1]=0;
    for(int hop=0;hop<8;hop++){alias[0]=0;unsigned int ip=dns_query(name,alias);
        if(ip)return ip;if(!alias[0]||ad_equal(name,alias))return 0;scpy(name,alias,sizeof(name));}
    return 0;
}


static unsigned int tcp_seq_n=0,tcp_ack_n2=0;
static unsigned short tcp_sp=0xC001,tcp_dp=80;
static unsigned int  tcp_dip=0;
static unsigned char tcp_mac[6];
static void tcp_send_seg(unsigned char*pl,unsigned short plen,unsigned char flags){
    if(plen>1460)return;
    mset(tx_f,0,1536);mcpy(tx_f,tcp_mac,6);mcpy(tx_f+6,nic_mac,6);tx_f[12]=8;tx_f[13]=0;
    unsigned char*ip=tx_f+14;ip[0]=0x45;unsigned short tot=(unsigned short)(20+20+plen);ip[2]=tot>>8;ip[3]=tot&0xFF;static unsigned short iid2=0x5555;iid2++;ip[4]=iid2>>8;ip[5]=iid2&0xFF;ip[6]=0x40;ip[8]=64;ip[9]=6;ip[12]=(my_ip>>24)&0xFF;ip[13]=(my_ip>>16)&0xFF;ip[14]=(my_ip>>8)&0xFF;ip[15]=my_ip&0xFF;ip[16]=(tcp_dip>>24)&0xFF;ip[17]=(tcp_dip>>16)&0xFF;ip[18]=(tcp_dip>>8)&0xFF;ip[19]=tcp_dip&0xFF;unsigned short ic=ip_cksum(ip,20);ip[10]=ic>>8;ip[11]=ic&0xFF;
    unsigned char*tcp=tx_f+34;tcp[0]=tcp_sp>>8;tcp[1]=tcp_sp&0xFF;tcp[2]=tcp_dp>>8;tcp[3]=tcp_dp&0xFF;tcp[4]=(tcp_seq_n>>24);tcp[5]=(tcp_seq_n>>16);tcp[6]=(tcp_seq_n>>8);tcp[7]=tcp_seq_n;tcp[8]=(tcp_ack_n2>>24);tcp[9]=(tcp_ack_n2>>16);tcp[10]=(tcp_ack_n2>>8);tcp[11]=tcp_ack_n2;tcp[12]=0x50;tcp[13]=flags;tcp[14]=0x10;tcp[15]=0; /* Bound in-flight data while native crypto runs. */
    unsigned char ps[1600];ps[0]=ip[12];ps[1]=ip[13];ps[2]=ip[14];ps[3]=ip[15];ps[4]=ip[16];ps[5]=ip[17];ps[6]=ip[18];ps[7]=ip[19];ps[8]=0;ps[9]=6;unsigned short tl=(unsigned short)(20+plen);ps[10]=tl>>8;ps[11]=tl&0xFF;mcpy(ps+12,tcp,20);if(plen)mcpy(ps+32,pl,plen);unsigned short tc=ip_cksum(ps,12+20+plen);tcp[16]=tc>>8;tcp[17]=tc&0xFF;if(plen)mcpy(tcp+20,pl,plen);
    nic_send(tx_f,(unsigned short)(14+20+20+plen));}

static int tcp_connect(unsigned int dip,unsigned short dport){
    unsigned int hop=ip_same_subnet(my_ip,dip)?dip:gw_ip;
    if(!hop)return 0;
    if(hop==gw_ip&&gw_mac_ok)mcpy(tcp_mac,gw_mac,6);
    else {if(!arp_resolve(hop,tcp_mac))return 0;
        if(hop==gw_ip){mcpy(gw_mac,tcp_mac,6);gw_mac_ok=1;}}
    tcp_dip=dip;tcp_dp=dport;unsigned int random;
    unsigned char ok=0;
    for(int i=0;i<10&&!ok;i++)
        __asm__ volatile("rdrand %0; setc %1"
            :"=r"(random),"=qm"(ok)::"cc");
    if(!ok)return 0;
    tcp_sp=49152+(random&16383);
    tcp_seq_n=random;tcp_ack_n2=0;
    for(int attempt=0;attempt<3;attempt++){
    tcp_send_seg(0,0,0x02);
    for(unsigned int started=clock_milliseconds(),polls=0;(polls<4000000u && (!clock_tsc_per_ms || (unsigned int)(clock_milliseconds()-started)<3000u));polls++){ task_yield64();
        unsigned short rl=nic_recv(rx_f,1518);unsigned char*tc2,*data;unsigned int data_len;
        if(!tcp_view(rx_f,rl,dip,dport,tcp_sp,&tc2,&data,&data_len))continue;
        if((tc2[13]&0x12)!=0x12)continue;
        if(net_read32(tc2+8)!=tcp_seq_n+1)continue;
        unsigned int ss=net_read32(tc2+4);
        tcp_ack_n2=ss+1;tcp_seq_n++;tcp_send_seg(0,0,0x10);
#ifdef ASTRA_NET_SELFTEST
        serial_puts("astra: tcp connected\n");
#endif
        return 1;}}
#ifdef ASTRA_NET_SELFTEST
    serial_puts("astra: tcp connect timed out\n");
#endif
    return 0;}

#define TLS_BUF 20480
static unsigned char tls_rbuf[TLS_BUF];
static unsigned int tls_rlen;
/* Single native TCP stream. Buffer bytes before acknowledging them, and
 * retransmit unacknowledged writes. Out-of-order data elicits duplicate ACKs. */
static int stream_closed;
static unsigned int stream_peer_ack;
static void stream_poll(void){
    unsigned short n=nic_recv(rx_f,1518);unsigned char*tcp,*data;unsigned int len;
    if(!tcp_view(rx_f,n,tcp_dip,tcp_dp,tcp_sp,&tcp,&data,&len))return;
    unsigned int seq=net_read32(tcp+4);
    if(tcp[13]&4){if(seq==tcp_ack_n2)stream_closed=2;return;}
    unsigned int ack=net_read32(tcp+8);
    if((tcp[13]&16)&&(int)(ack-stream_peer_ack)>=0&&(int)(tcp_seq_n-ack)>=0)stream_peer_ack=ack;
    if(len){
        unsigned int skip=tcp_ack_n2-seq;
        if((int)skip>=0&&skip<len&&len-skip<=TLS_BUF-tls_rlen){
            mcpy(tls_rbuf+tls_rlen,data+skip,len-skip);tls_rlen+=len-skip;tcp_ack_n2+=len-skip;}
        tcp_send_seg(0,0,0x10);
    }
    if((tcp[13]&1)&&seq+len==tcp_ack_n2){tcp_ack_n2++;tcp_send_seg(0,0,0x10);stream_closed=1;}
}
static int stream_read(void*ctx,unsigned char*out,size_t count){
    (void)ctx;for(unsigned int started=clock_milliseconds(),polls=0;!tls_rlen&&!stream_closed&&(polls<8000000u && (!clock_tsc_per_ms || (unsigned int)(clock_milliseconds()-started)<10000u));polls++){task_yield64();stream_poll();}
    if(!tls_rlen)return -1;unsigned int n=tls_rlen;if(n>count)n=(unsigned int)count;
    mcpy(out,tls_rbuf,n);tls_rlen-=n;for(unsigned int i=0;i<tls_rlen;i++)tls_rbuf[i]=tls_rbuf[i+n];return (int)n;
}
static int stream_write(void*ctx,const unsigned char*data,size_t count){
    (void)ctx;if(stream_closed)return -1;unsigned int n=count>1200?1200:(unsigned int)count;
    unsigned int start=tcp_seq_n,end=start+n;
    for(int attempt=0;attempt<3;attempt++){
        tcp_seq_n=start;tcp_send_seg((unsigned char*)data,(unsigned short)n,0x18);tcp_seq_n=end;
        for(unsigned int started=clock_milliseconds(),polls=0;!stream_closed&&(polls<4000000u && (!clock_tsc_per_ms || (unsigned int)(clock_milliseconds()-started)<3000u));polls++){ task_yield64();
            stream_poll();if(stream_peer_ack==end)return (int)n;
        }
    }return -1;
}
static void stream_reset(void){tls_rlen=0;stream_closed=0;stream_peer_ack=tcp_seq_n;}

static unsigned int dns_tcp_query(const unsigned char*pkt,unsigned int size,unsigned int id,const char*host,char alias[254]){
    if(!tcp_connect(dns_ip,ASTRA_DNS_PORT))return 0;stream_reset();
    unsigned char request[274],response[4096];request[0]=size>>8;request[1]=size;mcpy(request+2,pkt,size);
    if(stream_write(0,request,size+2)!=(int)size+2){tcp_send_seg(0,0,0x14);return 0;}
    unsigned int have=0,want=2;
    while(have<want){int n=stream_read(0,response+have,want-have);if(n<0)break;have+=n;
        if(have==2&&want==2){want=2+net_read16(response);if(want>sizeof(response)||want<14)break;}}
    tcp_send_seg(0,0,0x11);tcp_seq_n++;unsigned int ip=0;
    if(have!=want||ad_answer(response+2,have-2,id,host,&ip,alias)!=1)return 0;return ip;
}


static void tcp_test64(void){
    print("\r\n--- Native TCP ---\r\n");

    unsigned int ip=dns_resolve("example.com");

    if(!ip){
        print("[FAIL] TCP test DNS\r\n");
        return;
    }

    if(!tcp_connect(ip,80)){
        print("[FAIL] TCP connection\r\n");
        return;
    }

    print("[OK] TCP handshake completed\r\n");
    stream_reset();

    const char *request=
        "GET / HTTP/1.0\r\n"
        "Host: example.com\r\n"
        "Connection: close\r\n\r\n";

    unsigned int n=net_strlen(request);

    if(stream_write(0,(const unsigned char*)request,n)!=(int)n){
        print("[FAIL] HTTP request transmission\r\n");
        tcp_send_seg(0,0,0x14);
        return;
    }

    print("[OK] TCP request acknowledged\r\n");

    unsigned char response[1025];
    int received=stream_read(0,response,1024);

    if(received>0){
        response[received]=0;
        if(received>=5 &&
           response[0]=='H' && response[1]=='T' &&
           response[2]=='T' && response[3]=='P' &&
           response[4]=='/'){
            print("[OK] Native HTTP response received\r\n");
        }else{
            print("[WARN] Non-HTTP response received\r\n");
        }

        print((const char*)response);
        print("\r\n");
    }else{
        print("[FAIL] HTTP response timed out\r\n");
    }

    tcp_send_seg(0,0,0x14);
}

static void network_boot64(void){
    print("\r\n--- Native Ethernet ---\r\n");

    net_clock_init();

    if(clock_tsc_per_ms)
        print("[OK] Network clock calibrated\r\n");
    else
        print("[WARN] Network clock fallback\r\n");

    if(!pci_scan()){
        print("[FAIL] No supported Ethernet controller\r\n");
        return;
    }

    print("[OK] Ethernet controller: ");
    print(net_status);
    print("\r\n");

    print("MAC: ");
    const char *hex="0123456789ABCDEF";

    for(int i=0;i<6;i++){
        char b[4]={
            hex[nic_mac[i]>>4],
            hex[nic_mac[i]&15],
            i==5?0:':',
            0
        };
        print(b);
    }

    print("\r\n");

    if(nic_type==NIC_RTL8168){
        for(unsigned int start=clock_milliseconds(),i=0;
            i<10000000 &&
            (!clock_tsc_per_ms ||
             clock_milliseconds()-start<5000);
            i++){
            if(astra_r8168_link_up())break;
            __asm__ volatile("pause");
        }

        if(!astra_r8168_link_up()){
            print("[FAIL] Ethernet link down\r\n");
            return;
        }
    }

    print("Requesting DHCP configuration...\r\n");

    if(!dhcp_configure()){
        print("[FAIL] DHCP configuration\r\n");
        return;
    }

    print("[OK] DHCP configuration received\r\n");

    print("IP address: ");
    net_print_ip(my_ip);

    print("Subnet: ");
    net_print_ip(subnet);

    print("Gateway: ");
    net_print_ip(gw_ip);

    print("DNS server: ");
    net_print_ip(dns_ip);

    if(gw_ip && arp_resolve(gw_ip,gw_mac)){
        gw_mac_ok=1;
        print("[OK] Gateway ARP resolved\r\n");
    }else{
        print("[FAIL] Gateway ARP resolution\r\n");
    }


    print("\r\n--- Native DNS ---\r\n");

    const char *sites[]={
        "example.com",
        "google.com",
        "www.cern.ch"
    };

    for(int i=0;i<3;i++){
        print("Resolving ");
        print(sites[i]);
        print(": ");

        unsigned int ip=dns_resolve(sites[i]);

        if(ip){
            net_print_ip(ip);
            print("[OK] DNS resolution\r\n");
        }else{
            print("[FAIL] DNS resolution\r\n");
        }
    }

    print("--- Ethernet test complete ---\r\n");
}
