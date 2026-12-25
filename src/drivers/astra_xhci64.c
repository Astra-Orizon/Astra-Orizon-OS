/* Minimal polling xHCI + USB HID boot driver for Astra's real-PC path. */
#include "astra_xhci.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct __attribute__((packed)){u32 p0,p1,status,control;}trb_t;
typedef struct __attribute__((packed)){u32 p0,p1,size,reserved;}erst_t;
typedef struct __attribute__((packed)){u32 lo,hi;}ptr64_t;

#define XHCI_SLOTS 16
#define XHCI_CTX   64
#define XHCI_TRBS  32
#define XHCI_EVENTS 128

typedef struct{u8 used,slot,port,speed,protocol,interface,dci,max_packet,type;u8 old_report[8];}usb_dev_t;
#define XHCI_CONTROLLERS 4
typedef struct {
volatile u8*xbase;
volatile u8*xop;
volatile u8*xrun;
volatile u8*xdoor;
u32 xports,xctxsz,xevent_i,xevent_cycle,xppc;
u8 xcmd_i,xcmd_cycle;
ptr64_t dcbaa[256] __attribute__((aligned(64)));
ptr64_t scratch_ptrs[32] __attribute__((aligned(64)));
u8 scratch_pages[32][4096] __attribute__((aligned(4096)));
trb_t command_ring[XHCI_TRBS] __attribute__((aligned(512)));
trb_t event_ring[XHCI_EVENTS] __attribute__((aligned(2048)));
erst_t event_erst __attribute__((aligned(64)));
u8 device_ctx[XHCI_SLOTS][32*XHCI_CTX] __attribute__((aligned(64)));
u8 input_ctx[XHCI_SLOTS][33*XHCI_CTX] __attribute__((aligned(64)));
trb_t transfer_ring[XHCI_SLOTS][32][XHCI_TRBS] __attribute__((aligned(512)));
u8 transfer_i[XHCI_SLOTS][32],transfer_cycle[XHCI_SLOTS][32];
u8 report_data[XHCI_SLOTS][32][64] __attribute__((aligned(64)));
usb_dev_t devices[XHCI_SLOTS][32];
int keyboard_count,mouse_count,gamepad_count;
int xdebug, command_timeout;
} controller_t;
static controller_t controllers[XHCI_CONTROLLERS];
static controller_t *active;
static unsigned controller_count, poll_next;
static int last_debug;
#define xbase (active->xbase)
#define xop (active->xop)
#define xrun (active->xrun)
#define xdoor (active->xdoor)
#define xports (active->xports)
#define xctxsz (active->xctxsz)
#define xevent_i (active->xevent_i)
#define xevent_cycle (active->xevent_cycle)
#define xppc (active->xppc)
#define xcmd_i (active->xcmd_i)
#define xcmd_cycle (active->xcmd_cycle)
#define dcbaa (active->dcbaa)
#define scratch_ptrs (active->scratch_ptrs)
#define scratch_pages (active->scratch_pages)
#define command_ring (active->command_ring)
#define event_ring (active->event_ring)
#define event_erst (active->event_erst)
#define device_ctx (active->device_ctx)
#define input_ctx (active->input_ctx)
#define transfer_ring (active->transfer_ring)
#define transfer_i (active->transfer_i)
#define transfer_cycle (active->transfer_cycle)
#define report_data (active->report_data)
#define devices (active->devices)
#define keyboard_count (active->keyboard_count)
#define mouse_count (active->mouse_count)
#define gamepad_count (active->gamepad_count)
#define xdebug (active->xdebug)

static void zero(void*d,u32 n){u8*p=d;while(n--)*p++=0;}
static void copy(void*d,const void*s,u32 n){u8*dd=d;const u8*ss=s;while(n--)*dd++=*ss++;}
static u32 r32(volatile u8*b,u32 o){return*(volatile u32*)(b+o);}
static void w32(volatile u8*b,u32 o,u32 v){*(volatile u32*)(b+o)=v;}
static void w64(volatile u8*b,u32 o,const void*p){w32(b,o,(u32)(unsigned long)p);w32(b,o+4,(u32)((unsigned long)p>>32));}
static void barrier(void){__asm__ volatile("mfence":::"memory");}
static volatile u32 delay_sink;
static void delay_us(u32 usec){
    /* This freestanding build has no scheduler or firmware timer after
     * ExitBootServices. A volatile recovery loop deliberately errs long;
     * USB requires minimum delays here and tolerates additional settling. */
    while(usec--)for(int n=0;n<1000;n++)delay_sink++;}

static void ring_init(trb_t*ring,u8*index,u8*cycle){
    zero(ring,sizeof(trb_t)*XHCI_TRBS);*index=0;*cycle=1;
    ring[XHCI_TRBS-1].p0=(u32)(unsigned long)ring;
    ring[XHCI_TRBS-1].control=(6u<<10)|(1u<<1)|1u;}
static trb_t*ring_push(trb_t*ring,u8*index,u8*cycle,u32 p0,u32 p1,u32 status,u32 control){
    trb_t*t=&ring[*index];t->p0=p0;t->p1=p1;t->status=status;barrier();t->control=control|*cycle;
    (*index)++;if(*index==XHCI_TRBS-1){
        ring[XHCI_TRBS-1].control=(6u<<10)|(1u<<1)|*cycle;
        *index=0;*cycle^=1;}
    return t;}


static int event_take(trb_t*out){
    volatile trb_t*e=&event_ring[xevent_i];

    u32 c=e->control;
    if((c&1u)!=xevent_cycle)return 0;

    barrier();

    u32 status=e->status;
    if(!(status>>24))return 0;

    out->p0=e->p0;
    out->p1=e->p1;
    out->status=status;
    out->control=c;

    barrier();

    xevent_i++;
    if(xevent_i==XHCI_EVENTS){
        xevent_i=0;
        xevent_cycle^=1;
    }

    *(volatile unsigned long*)(xrun+0x38)=
        (unsigned long)&event_ring[xevent_i]|8UL;

    barrier();
    return 1;
}

static int wait_event(u32 wanted,u8 slot,u8 dci,u32 command_ptr,trb_t*out){
    /* Commands complete quickly, but physical USB devices may spend hundreds
     * of milliseconds in bus-level retries before producing a transfer
     * event. QEMU completes immediately and previously hid this distinction. */
    u32 limit=wanted==32?240000000u:120000000u;
    for(u32 spin=0;spin<limit;spin++){
        trb_t e;if(!event_take(&e))continue;u32 type=(e.control>>10)&63u;
        if(type!=wanted)continue;
        if(command_ptr && (e.p0!=command_ptr || e.p1))continue;
        if(slot&&((e.control>>24)&255u)!=slot)continue;
        if(dci&&((e.control>>16)&31u)!=dci)continue;
        if(out)copy(out,&e,sizeof(e));return 1;}
    return 0;}
static int command(u32 p0,u32 p1,u32 control,u8*slot_out){
    trb_t *submitted=ring_push(command_ring,&xcmd_i,&xcmd_cycle,p0,p1,0,control);
    barrier();w32(xdoor,0,0);trb_t e;
    if(!wait_event(33,0,0,(u32)(unsigned long)submitted,&e)){active->command_timeout=1;xdebug=-100;return 0;}
    u8 cc=(u8)(e.status>>24);if(slot_out)*slot_out=(u8)(e.control>>24);
    if(cc!=1)xdebug=100+(int)cc;
    return cc==1;}

static u32*ictx(u8 slot,u32 index){return(u32*)(input_ctx[slot]+index*xctxsz);}
static u32*dctx(u8 slot,u32 index){return(u32*)(device_ctx[slot]+index*xctxsz);}
static void transfer_init(u8 slot,u8 dci){ring_init(transfer_ring[slot][dci],&transfer_i[slot][dci],&transfer_cycle[slot][dci]);}

static int control_transfer(u8 slot,const u8 setup[8],void*data,u16 length,int in){
    trb_t*ring=transfer_ring[slot][1];u8*i=&transfer_i[slot][1],*cycle=&transfer_cycle[slot][1];
    u32 a=(u32)setup[0]|((u32)setup[1]<<8)|((u32)setup[2]<<16)|((u32)setup[3]<<24);
    u32 b=(u32)setup[4]|((u32)setup[5]<<8)|((u32)setup[6]<<16)|((u32)setup[7]<<24);
    u32 trt=length?(in?3u:2u):0u;
    /* Setup/Data/Status are intrinsically one control TD. CH must remain
     * clear; setting it is tolerated by QEMU but stalls some AMD xHCs. */
    ring_push(ring,i,cycle,a,b,8,(2u<<10)|(1u<<6)|(trt<<16));
    if(length)ring_push(ring,i,cycle,(u32)(unsigned long)data,0,length,(3u<<10)|(in?(1u<<16):0));
    ring_push(ring,i,cycle,0,0,0,(4u<<10)|(1u<<5)|((!length||!in)?(1u<<16):0));
    barrier();w32(xdoor,(u32)slot*4u,1);trb_t e;
    if(!wait_event(32,slot,1,0,&e)){xdebug=-201;return-1;}
    u8 cc=(u8)(e.status>>24);if(cc!=1&&cc!=13){xdebug=-(300+(int)cc);return-1;}
    return length-(int)(e.status&0xFFFFFFu);}
static int get_descriptor(u8 slot,u8 type,u8 index,void*data,u16 length){
    u8 s[8]={0x80,6,index,type,0,0,(u8)length,(u8)(length>>8)};
    return control_transfer(slot,s,data,length,1);}
static int set_configuration(u8 slot,u8 value){u8 s[8]={0,9,value,0,0,0,0,0};return control_transfer(slot,s,0,0,0)>=0;}
static int set_protocol(u8 slot,u8 interface,u8 mode){u8 s[8]={0x21,11,mode,0,interface,0,0,0};return control_transfer(slot,s,0,0,0)>=0;}

static u8 interval_value(u8 speed,u8 interval){
    if(speed>=3)return interval?(interval>16?15:interval-1):0;
    u8 power=0;u16 value=1;while((value<<1)<=interval&&power<7){value<<=1;power++;}return(u8)(power+3);}

static int configure_hid(u8 slot,u8 port,u8 speed){
    xdebug=1300+port;
    static u8 descriptor[512] __attribute__((aligned(512)));
    static u8 head[64] __attribute__((aligned(64)));
    /* USB enumeration starts with exactly eight descriptor bytes because a
     * full-speed device may use an EP0 packet size larger than the initial
     * eight-byte default. Asking for all 18 bytes first makes real devices
     * return a packet the xHC considers oversized (transaction error). */
    int got=get_descriptor(slot,1,0,head,8);
    if(got<8){if(xdebug>=0)xdebug=1400+port;return 0;}
    u16 mps=speed>=4?(u16)(1u<<head[7]):head[7];
    if(!mps)mps=speed==3?64:8;
    /* Update endpoint zero's packet size before requesting the full device
     * descriptor. SuperSpeed encodes bMaxPacketSize0 as a power of two. */
    zero(input_ctx[slot],33*xctxsz);ictx(slot,0)[1]=2u;
    copy(ictx(slot,2),dctx(slot,1),xctxsz);ictx(slot,2)[1]=(ictx(slot,2)[1]&0xFFFFu)|((u32)mps<<16);
    if(!command((u32)(unsigned long)input_ctx[slot],0,(13u<<10)|((u32)slot<<24),0)){if(xdebug>=0)xdebug=1500+port;return 0;}
    got=get_descriptor(slot,1,0,head,18);
    if(got<18){if(xdebug>=0)xdebug=1400+port;return 0;}
    int k60=head[8]==0x1c && head[9]==0x1b && head[10]==0xc7 && head[11]==0x1b;
    got=get_descriptor(slot,2,0,descriptor,9);if(got<9){if(xdebug>=0)xdebug=1600+port;return 0;}
    u16 total=(u16)descriptor[2]|((u16)descriptor[3]<<8);if(total>sizeof(descriptor))total=sizeof(descriptor);
    got=get_descriptor(slot,2,0,descriptor,total);if(got<9){if(xdebug>=0)xdebug=1700+port;return 0;}
    typedef struct{u8 iface,proto,ep,interval,dci,type;u16 mps;}hid_ep_t;
    hid_ep_t hid[8];int hid_count=0,is_hid=0;u8 iface=0,proto=0;
    for(int p=0;p+2<=got;){u8 len=descriptor[p],type=descriptor[p+1];if(len<2||p+len>got)break;
        if(type==4&&len>=9){is_hid=descriptor[p+5]==3 && descriptor[p+3]==0 && (!k60 || descriptor[p+2]==0);iface=descriptor[p+2];proto=descriptor[p+7];}
        else if(type==5&&len>=7&&is_hid&&(descriptor[p+2]&0x80)&&(descriptor[p+3]&3)==3&&hid_count<8){
            u8 ep=descriptor[p+2],dci=(u8)(((ep&15u)*2u)+1u);u16 raw=(u16)descriptor[p+4]|((u16)descriptor[p+5]<<8);
            u16 packet=(u16)((raw&0x7ffu)*(1u+((raw>>11)&3u)));
            if(dci<32&&packet){hid[hid_count].iface=iface;hid[hid_count].proto=proto;hid[hid_count].ep=ep;hid[hid_count].interval=descriptor[p+6];hid[hid_count].dci=dci;hid[hid_count].mps=packet;
                hid[hid_count].type=k60?ASTRA_USB_REPORT_K60:proto==1?ASTRA_USB_REPORT_KEYBOARD:(proto==2?ASTRA_USB_REPORT_MOUSE:ASTRA_USB_REPORT_GAMEPAD);hid_count++;}}
        p+=len;}
    if(!hid_count){xdebug=1800+port;return 0;}
    if(!set_configuration(slot,descriptor[5])){xdebug=2000+port;return 0;}
    zero(input_ctx[slot],33*xctxsz);ictx(slot,0)[1]=1u;
    copy(ictx(slot,1),dctx(slot,0),xctxsz);
    u8 max_dci=1;
    for(int n=0;n<hid_count;n++){
        u8 dci=hid[n].dci;u16 packet=hid[n].mps;if(packet>64)packet=64;
        transfer_init(slot,dci);ictx(slot,0)[1]|=1u<<dci;if(dci>max_dci)max_dci=dci;
        u32*ec=ictx(slot,(u32)dci+1u);ec[0]=(u32)interval_value(speed,hid[n].interval)<<16;
        ec[1]=(3u<<1)|(7u<<3)|((u32)hid[n].mps<<16);
        ec[2]=(u32)(unsigned long)transfer_ring[slot][dci]|1u;ec[3]=0;ec[4]=(u32)packet|((u32)hid[n].mps<<16);}
    ictx(slot,1)[0]=(ictx(slot,1)[0]&0x07FFFFFFu)|((u32)max_dci<<27);
    if(!command((u32)(unsigned long)input_ctx[slot],0,(12u<<10)|((u32)slot<<24),0)){if(xdebug>=0)xdebug=1900+port;return 0;}
    for(int n=0;n<hid_count;n++){
        u8 dci=hid[n].dci;usb_dev_t*d=&devices[slot][dci];
        if(hid[n].proto==1||hid[n].proto==2){if(!set_protocol(slot,hid[n].iface,k60?1:0))continue;}
        d->used=1;d->slot=slot;d->port=port;d->speed=speed;d->protocol=hid[n].proto;d->interface=hid[n].iface;d->dci=dci;d->max_packet=(u8)(hid[n].mps>64?64:hid[n].mps);
        d->type=hid[n].type;if(d->type==ASTRA_USB_REPORT_KEYBOARD || d->type==ASTRA_USB_REPORT_K60)keyboard_count++;else if(d->type==ASTRA_USB_REPORT_MOUSE)mouse_count++;else gamepad_count++;
    }
    xdebug=3000+port;return 1;}

static int port_reset(u8 port,u8*speed){
    volatile u8*reg=xop+0x400u+((u32)port-1u)*16u;u32 v=r32(reg,0);
    if(xppc&&!(v&(1u<<9))){w32(reg,0,(v&0x0e00c200u)|(1u<<9));delay_us(20000);v=r32(reg,0);}
    if(!(v&1u))return 0;
    if(!(v&2u)){w32(reg,0,(v&0x0e00c200u)|(1u<<4));
        for(u32 t=0;t<3000000u;t++){v=r32(reg,0);if(!(v&(1u<<4))&&(v&2u))break;}
        v=r32(reg,0);delay_us(20000);}
    if(!(v&2u))return 0;*speed=(u8)((v>>10)&15u);return *speed!=0;}

static int enumerate_port(u8 port){
    u8 speed=0;xdebug=1000+port;if(!port_reset(port,&speed))return 0;xdebug=1100+port;u8 slot=0;
    if(!command(0,0,9u<<10,&slot)||!slot||slot>=XHCI_SLOTS)return 0;xdebug=1200+port;
    zero(device_ctx[slot],32*xctxsz);zero(input_ctx[slot],33*xctxsz);dcbaa[slot].lo=(u32)(unsigned long)device_ctx[slot];dcbaa[slot].hi=0;barrier();
    transfer_init(slot,1);ictx(slot,0)[1]=3u;
    u32*sc=ictx(slot,1);sc[0]=((u32)speed<<20)|(1u<<27);sc[1]=(u32)port<<16;
    u32*ep0=ictx(slot,2);u16 mps=speed>=4?512:(speed==3?64:8);
    ep0[1]=(3u<<1)|(4u<<3)|((u32)mps<<16);ep0[2]=(u32)(unsigned long)transfer_ring[slot][1]|1u;ep0[4]=8;
    if(!command((u32)(unsigned long)input_ctx[slot],0,(11u<<10)|((u32)slot<<24),0))return 0;
    /* Allow the device to recover after the controller issues SET_ADDRESS
     * as part of Address Device before starting endpoint-zero traffic. */
    delay_us(20000);
    return configure_hid(slot,port,speed);}

static int legacy_handoff(u32 hcc){
    u32 off=((hcc>>16)&0xFFFFu)*4u;
    for(int guard=0;off&&off<0x10000u&&guard<64;guard++){
        u32 cap=r32(xbase,off),id=cap&255u,next=(cap>>8)&255u;
        if(id==1){w32(xbase,off,cap|(1u<<24));for(u32 t=0;t<1000 && (r32(xbase,off)&(1u<<16));t++)delay_us(1000);
            if(r32(xbase,off)&(1u<<16))return 0;
            w32(xbase,off+4,0);}
        if(!next)break;off+=next*4u;}
    return 1;}

static int init_controller(unsigned long mmio){
    xdebug=1;xbase=(volatile u8*)(unsigned long)mmio;if(!xbase)return 0;u32 caplen=r32(xbase,0)&255u,hcs1=r32(xbase,4),hcs2=r32(xbase,8),hcc=r32(xbase,0x10);xdebug=2;
    xports=hcs1>>24;xppc=(hcc>>3)&1u;xctxsz=(hcc&(1u<<2))?64u:32u;if(!xports||xports>255)return 0;
    if(!legacy_handoff(hcc)){xdebug=-6;return 0;}
    xop=xbase+caplen;xdoor=xbase+(r32(xbase,0x14)&~3u);xrun=xbase+(r32(xbase,0x18)&~31u);xdebug=3;
    w32(xop,0,r32(xop,0)&~1u);for(u32 t=0;t<2000u;t++){if(r32(xop,4)&1u)break;delay_us(1000);}
    if(!(r32(xop,4)&1u)){xdebug=-1;return 0;}
    w32(xop,0,r32(xop,0)|(1u<<1));for(u32 t=0;t<10000u;t++){if(!(r32(xop,0)&(1u<<1)))break;delay_us(1000);}
    if(r32(xop,0)&(1u<<1)){xdebug=-2;return 0;}for(u32 t=0;t<10000u;t++){if(!(r32(xop,4)&(1u<<11)))break;delay_us(1000);}
    if(r32(xop,4)&(1u<<11)){xdebug=-4;return 0;}
    if(!(r32(xop,8)&1u)){xdebug=-3;return 0;}xdebug=4;
    zero(dcbaa,sizeof(dcbaa));zero(devices,sizeof(devices));keyboard_count=mouse_count=gamepad_count=0;
    u32 scratch=(((hcs2>>21)&31u)<<5)|((hcs2>>27)&31u);if(scratch>32)return 0;
    if(scratch){for(u32 i=0;i<scratch;i++){scratch_ptrs[i].lo=(u32)(unsigned long)scratch_pages[i];scratch_ptrs[i].hi=0;}dcbaa[0].lo=(u32)(unsigned long)scratch_ptrs;dcbaa[0].hi=0;}
    ring_init(command_ring,&xcmd_i,&xcmd_cycle);zero(event_ring,sizeof(event_ring));xevent_i=0;xevent_cycle=1;
    event_erst.p0=(u32)(unsigned long)event_ring;event_erst.p1=0;event_erst.size=XHCI_EVENTS;event_erst.reserved=0;
    w64(xop,0x30,dcbaa);w32(xop,0x18,(u32)(unsigned long)command_ring|1u);w32(xop,0x1C,0);
    /* ERSTBA starts the event-ring state machine (xHCI 4.9.4). */
    w32(xrun+0x20,8,1);
    w64(xrun+0x20,0x18,event_ring);
    barrier();
    w64(xrun+0x20,0x10,&event_erst);
    u32 maxslots=hcs1&255u;if(maxslots>XHCI_SLOTS-1)maxslots=XHCI_SLOTS-1;w32(xop,0x38,maxslots);
    w32(xop,0,r32(xop,0)|1u);for(u32 t=0;t<2000u;t++){if(!(r32(xop,4)&1u))break;delay_us(1000);}if(r32(xop,4)&1u){xdebug=-5;return 0;}xdebug=5;
    /* Verify command DMA independently of port and endpoint setup. */
    if(!command(0,0,23u<<10,0))return 0;
    /* Controllers with per-port power control may report CCS clear until PP
     * is enabled. Power every port before testing for a connected device. */
    if(xppc)for(u32 p=1;p<=xports;p++){
        volatile u8*reg=xop+0x400u+(p-1u)*16u;u32 v=r32(reg,0);
        if(!(v&(1u<<9)))w32(reg,0,(v&0x0e00c200u)|(1u<<9));}
    /* Real controllers and wireless receivers can take substantially longer
     * than QEMU to expose CCS after reset. Allow 100 ms for power recovery,
     * then discover newly visible ports for another 500 ms. */
    delay_us(100000);u8 attempted[256];zero(attempted,sizeof(attempted));
    for(u32 round=0;round<20&&!active->command_timeout;round++){
        for(u32 p=1;p<=xports;p++){
            if(!active->command_timeout&&!attempted[p]&&(r32(xop,0x400u+(p-1u)*16u)&1u)){
                attempted[p]=1;enumerate_port((u8)p);}}
        if(round<19)delay_us(10000);}
    if(keyboard_count||mouse_count||gamepad_count){
        for(u8 slot=1;slot<XHCI_SLOTS;slot++)
        for(u8 dci=2;dci<32;dci++){
            usb_dev_t*d=&devices[slot][dci];
            if(!d->used)continue;
            zero(report_data[slot][dci],64);
            ring_push(transfer_ring[slot][dci],
                &transfer_i[slot][dci],
                &transfer_cycle[slot][dci],
                (u32)(unsigned long)report_data[slot][dci],0,
                d->max_packet,(1u<<10)|(1u<<5)|(1u<<2));
            barrier();
            w32(xdoor,(u32)slot*4u,dci);
        }
        return 1;
    }
    /* No endpoints to poll on this controller. */
    w32(xop,0,r32(xop,0)&~1u);
    for(u32 t=0;t<2000u;t++){if(r32(xop,4)&1u)break;delay_us(1000);}
    return 0;}

static int poll_controller(astra_usb_report_t*report){
    if(!report||!xbase)return 0;trb_t e;
    while(event_take(&e)){
        if(((e.control>>10)&63u)!=32)continue;u8 slot=(u8)(e.control>>24),dci=(u8)((e.control>>16)&31u),cc=(u8)(e.status>>24);
        if(slot>=XHCI_SLOTS||dci>=32||!devices[slot][dci].used)continue;
        usb_dev_t*d=&devices[slot][dci];u32 residual=e.status&0xFFFFFFu;u32 len=d->max_packet>residual?d->max_packet-residual:0;
        if((cc==1||cc==13)&&len){report->type=d->type;report->length=(u8)(len>64?64:len);copy(report->data,report_data[slot][dci],report->length);}
        zero(report_data[slot][dci],64);ring_push(transfer_ring[slot][dci],&transfer_i[slot][dci],&transfer_cycle[slot][dci],(u32)(unsigned long)report_data[slot][dci],0,d->max_packet,(1u<<10)|(1u<<5)|(1u<<2));barrier();w32(xdoor,(u32)slot*4u,dci);
        if((cc==1||cc==13)&&len)return 1;}
    return 0;}

int astra_xhci_init64(unsigned long mmio){
    if(controller_count>=XHCI_CONTROLLERS){last_debug=-7;return 0;}
    active=&controllers[controller_count++];
    int ok=init_controller(mmio);
    last_debug=xdebug;
    return ok;
}

int astra_xhci_poll(astra_usb_report_t*report){
    for(unsigned n=0;n<controller_count;n++){
        unsigned i=(poll_next+n)%controller_count;
        active=&controllers[i];
        if(!(keyboard_count||mouse_count||gamepad_count))continue;
        if(poll_controller(report)){
            poll_next=(i+1)%controller_count;
            return 1;
        }
    }
    return 0;
}

int astra_xhci_keyboard_ready(void){
    for(unsigned i=0;i<controller_count;i++){
        active=&controllers[i];
        if(keyboard_count)return 1;
    }
    return 0;
}

int astra_xhci_mouse_ready(void){
    for(unsigned i=0;i<controller_count;i++){
        active=&controllers[i];
        if(mouse_count)return 1;
    }
    return 0;
}

int astra_xhci_gamepad_ready(void){
    for(unsigned i=0;i<controller_count;i++){
        active=&controllers[i];
        if(gamepad_count)return 1;
    }
    return 0;
}

int astra_xhci_debug_code(void){
    return last_debug;
}
