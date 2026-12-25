/* Polling Realtek RTL8111/RTL8168/RTL8411 descriptor-mode driver. */
#include "astra_r8168.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef struct __attribute__((packed)){volatile u32 opts1,opts2;u32 low,high;}rtl_desc_t;

#define RX_COUNT 32
#define TX_COUNT 8
#define BUF_SIZE 2048
#define OWN (1u<<31)
#define EOR (1u<<30)
#define FS  (1u<<29)
#define LS  (1u<<28)

static volatile u8*base;
static rtl_desc_t rx_desc[RX_COUNT] __attribute__((aligned(256)));
static rtl_desc_t tx_desc[TX_COUNT] __attribute__((aligned(256)));
static u8 rx_buf[RX_COUNT][BUF_SIZE] __attribute__((aligned(16)));
static u8 tx_buf[TX_COUNT][BUF_SIZE] __attribute__((aligned(16)));
static u32 rx_index,tx_index;
static u32 tx_packets,rx_packets,mac_version;
static int rtl_debug;

static u8 r8(u32 o){return*(volatile u8*)(base+o);}
static u16 r16(u32 o){return*(volatile u16*)(base+o);}
static u32 r32(u32 o){return*(volatile u32*)(base+o);}
static void w8(u32 o,u8 v){*(volatile u8*)(base+o)=v;}
static void w16(u32 o,u16 v){*(volatile u16*)(base+o)=v;}
static void w32(u32 o,u32 v){*(volatile u32*)(base+o)=v;}
static void copy(void*d,const void*s,u32 n){u8*dd=d;const u8*ss=s;while(n--)*dd++=*ss++;}
static void zero(void*d,u32 n){u8*p=d;while(n--)*p++=0;}
static void barrier(void){__asm__ volatile("":::"memory");}

static int wait_bit(u32 reg,u32 bit,int high){
    for(u32 t=0;t<200000u;t++)if(!!(r32(reg)&bit)==!!high)return 1;
    return 0;}
static u16 ephy_read(u8 reg){
    w32(0x80,(u32)(reg&31u)<<16);if(!wait_bit(0x80,0x80000000u,1)){rtl_debug=-210;return 0xffffu;}return(u16)r32(0x80);}
static void ephy_write(u8 reg,u16 value){
    w32(0x80,0x80000000u|((u32)(reg&31u)<<16)|value);if(!wait_bit(0x80,0x80000000u,0))rtl_debug=-211;}
static u32 eri_read(u16 reg){
    w32(0x74,0x0000f000u|reg);if(!wait_bit(0x74,0x80000000u,1)){rtl_debug=-220;return 0xffffffffu;}return r32(0x70);}
static void eri_write(u16 reg,u32 mask,u32 value){
    w32(0x70,value);w32(0x74,0x80000000u|mask|reg);if(!wait_bit(0x74,0x80000000u,0))rtl_debug=-221;}
static void eri_modify(u16 reg,u32 clear,u32 set){u32 v=eri_read(reg);if(v!=0xffffffffu)eri_write(reg,0x0000f000u,(v&~clear)|set);}
static u16 mac_ocp_read(u16 reg){w32(0xB0,(u32)reg<<15);return(u16)r32(0xB0);}
static void mac_ocp_write(u16 reg,u16 value){w32(0xB0,0x80000000u|((u32)reg<<15)|value);}
static void mac_ocp_modify(u16 reg,u16 clear,u16 set){u16 v=mac_ocp_read(reg);mac_ocp_write(reg,(u16)((v&~clear)|set));}

static void start_8168h(void){
    static const struct{u8 reg;u16 clear,set;}ephy[]={
        {0x1e,0x0800,0x0001},{0x1d,0x0000,0x0800},{0x05,0xffff,0x2089},
        {0x06,0xffff,0x5881},{0x04,0xffff,0x854a},{0x01,0xffff,0x068b}};
    for(u32 i=0;i<sizeof(ephy)/sizeof(ephy[0]);i++)ephy_write(ephy[i].reg,(u16)((ephy_read(ephy[i].reg)&~ephy[i].clear)|ephy[i].set));
    eri_write(0xc8,0x0000f000u,0x00080002u);eri_write(0xe8,0x0000f000u,0x00100006u);
    eri_write(0xcc,0x00001000u,0x38u);eri_write(0xd0,0x00001000u,0x48u);
    eri_modify(0xdc,1u,0);eri_modify(0xdc,0,0x001du);
    eri_write(0x5f0,0x00003000u,0x4f87u);
    w32(0xf0,r32(0xf0)&~(1u<<19));eri_write(0xc0,0x00003000u,0);eri_write(0xb8,0x00003000u,0);
    w8(0xd0,(u8)(r8(0xd0)&~0xc0u));w8(0xf2,(u8)(r8(0xf2)&~0x40u));eri_modify(0x1b0,1u<<12,0);
    w8(0x54,(u8)(r8(0x54)&~2u));
    mac_ocp_modify(0xe056,0x00f0,0);mac_ocp_modify(0xe052,0x6000,0x8008);
    mac_ocp_modify(0xe0d6,0x01ff,0x017f);mac_ocp_modify(0xd420,0x0fff,0x047f);
    mac_ocp_write(0xe63e,1);mac_ocp_write(0xe63e,0);mac_ocp_write(0xc094,0);mac_ocp_write(0xc09e,0);}

int astra_r8168_init(unsigned int mmio,unsigned char mac[6]){
    if(!mmio||!mac)return 0;base=(volatile u8*)(unsigned long)mmio;rtl_debug=1;mac_version=(r32(0x40)>>20)&0x7cfu;
    w8(0x37,0x10);for(u32 t=0;t<2000000u;t++)if(!(r8(0x37)&0x10))break;
    if(r8(0x37)&0x10){rtl_debug=-100;return 0;}
    for(int i=0;i<6;i++)mac[i]=r8((u32)i);
    int nonzero=0;for(int i=0;i<6;i++)if(mac[i])nonzero=1;if(!nonzero){rtl_debug=-101;return 0;}
    w8(0x50,0xC0);w8(0x53,(u8)(r8(0x53)&~0x80u));w8(0x56,(u8)(r8(0x56)&~1u));
    if(mac_version==0x541u)start_8168h();
    w16(0x3C,0);w16(0x3E,0xFFFF);w16(0xE2,0);
    w16(0xE0,(u16)(r16(0xE0)|0x0008u));w16(0xDA,BUF_SIZE);
    zero(rx_desc,sizeof(rx_desc));zero(tx_desc,sizeof(tx_desc));rx_index=tx_index=tx_packets=rx_packets=0;
    for(u32 i=0;i<RX_COUNT;i++){
        
        rx_desc[i].low=(u32)(unsigned long)rx_buf[i];
        rx_desc[i].high=(u32)((unsigned long)rx_buf[i]>>32);
    rx_desc[i].opts2=0;
        rx_desc[i].opts1=OWN|BUF_SIZE|(i==RX_COUNT-1?EOR:0);}
    for(u32 i=0;i<TX_COUNT;i++){
        
        tx_desc[i].low=(u32)(unsigned long)tx_buf[i];
        tx_desc[i].high=(u32)((unsigned long)tx_buf[i]>>32);
    tx_desc[i].opts2=0;
        tx_desc[i].opts1=(i==TX_COUNT-1?EOR:0);}
    barrier();
    w32(0xE8,(u32)((unsigned long)rx_desc>>32));
    w32(0xE4,(u32)(unsigned long)rx_desc);
    w32(0x24,(u32)((unsigned long)tx_desc>>32));
    w32(0x20,(u32)(unsigned long)tx_desc);

    w32(0x44,0x0000E70Eu);w32(0x40,0x03000700u);w8(0xEC,0x3F);
    w32(0x08,0xffffffffu);w32(0x0C,0xffffffffu);
    
    /* Restore the controller's native MAC address. */
    w32(0x04,(u32)mac[4]|((u32)mac[5]<<8));
    (void)r32(0x04);

    w32(0x00,(u32)mac[0]|
        ((u32)mac[1]<<8)|
        ((u32)mac[2]<<16)|
        ((u32)mac[3]<<24));
    (void)r32(0x00);

    w8(0x37,0x0C);
    w32(0x44,0x0000E70Eu);
    (void)r32(0x44);
    w8(0x50,0);
if((r8(0x37)&0x0C)!=0x0C){rtl_debug=-102;return 0;}rtl_debug=(int)mac_version;return 1;}

void astra_r8168_send(const unsigned char*frame,unsigned int length){
    if(!base||!frame)return;if(length>BUF_SIZE)return;unsigned int wire_length=length<60?60:length;
    rtl_desc_t*d=&tx_desc[tx_index];for(u32 t=0;t<1000000u&&(d->opts1&OWN);t++);
    if(d->opts1&OWN)return;copy(tx_buf[tx_index],frame,length);zero(tx_buf[tx_index]+length,wire_length-length);barrier();
    d->opts2=0;d->opts1=OWN|FS|LS|wire_length|(tx_index==TX_COUNT-1?EOR:0);barrier();w8(0x38,0x40);
    tx_index=(tx_index+1u)%TX_COUNT;tx_packets++;}

unsigned short astra_r8168_recv(unsigned char*frame,unsigned short maximum){
    if(!base||!frame)return 0;rtl_desc_t*d=&rx_desc[rx_index];barrier();u32 opts=d->opts1;
    if(opts&OWN)return 0;u32 length=opts&0x3FFFu;unsigned short result=0;
    if((opts&(FS|LS))==(FS|LS)&&length>=4&&length<=BUF_SIZE){length-=4;if(length>maximum)length=maximum;copy(frame,rx_buf[rx_index],length);result=(unsigned short)length;rx_packets++;}
    d->opts2=0;barrier();d->opts1=OWN|BUF_SIZE|(rx_index==RX_COUNT-1?EOR:0);rx_index=(rx_index+1u)%RX_COUNT;
    return result;}

int astra_r8168_link_up(void){return base&&(r8(0x6c)&2u)!=0;}
unsigned int astra_r8168_tx_packets(void){return tx_packets;}
unsigned int astra_r8168_rx_packets(void){return rx_packets;}
int astra_r8168_debug_code(void){return rtl_debug;}
