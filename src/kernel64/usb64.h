
#ifndef AEVUM_USB64_H
#define AEVUM_USB64_H
#include "../drivers/astra_xhci.h"
extern int astra_xhci_init64(unsigned long mmio);

static void usb_boot64(void);

static void usb_key64(unsigned char data){
    if(data==0x2a||data==0x36){
        shift64=1;
        return;
    }

    if(data==0xaa||data==0xb6){
        shift64=0;
        return;
    }

    if(data==0x1d){
        ctrl64=1;
        return;
    }

    if(data==0x9d){
        ctrl64=0;
        return;
    }

    if(data&0x80)return;

    cursor_restore64();

    if(panel64){
        if(data==1)panel64=0;
    }else if(app64==0){
        terminal_key64(data);
    }else if(app64==1||app64==3||
             app64==4||app64==6||app64==7){
        other_app_key64(data);
    }else if((app64==2||app64==5)&&data==1){
        close_window64(app64);
    }

    scene64();
    cursor_draw64();
}
static unsigned char hid_to_set1(unsigned char usage,int*extended){
    static const unsigned char letters[26]={0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C};
    static const unsigned char symbols[12]={0x0C,0x0D,0x1A,0x1B,0x2B,0x2B,0x27,0x28,0x29,0x33,0x34,0x35};
    *extended=0;if(usage>=4&&usage<=29)return letters[usage-4];
    if(usage>=30&&usage<=38)return(unsigned char)(usage-28);if(usage==39)return 0x0B;
    if(usage==40)return 0x1C;if(usage==41)return 0x01;if(usage==42)return 0x0E;if(usage==43)return 0x0F;if(usage==44)return 0x39;
    if(usage>=45&&usage<=56)return symbols[usage-45];if(usage==57)return 0x3A;
    if(usage>=58&&usage<=67)return(unsigned char)(0x3B+usage-58);if(usage==68)return 0x57;if(usage==69)return 0x58;
    if(usage==76){*extended=1;return 0x53;}if(usage==79){*extended=1;return 0x4D;}if(usage==80){*extended=1;return 0x4B;}
    if(usage==81){*extended=1;return 0x50;}if(usage==82){*extended=1;return 0x48;}return 0;}
static int hid_report_has(const unsigned char*r,unsigned char usage){for(int i=2;i<8;i++)if(r[i]==usage)return 1;return 0;}

static void usb_usage64(unsigned int usage){
    int ext=0;
    unsigned char sc=hid_to_set1(usage,&ext);
    if(sc)usb_key64(sc);
}

static void usb_poll64(void){
    static unsigned char old_keys[8];
    static unsigned char old_bitmap[19];
    static int left=0,right=0;

    astra_usb_report_t r;

    for(int guard=0;
        guard<16&&astra_xhci_poll(&r);
        guard++){

        if(r.type==ASTRA_USB_REPORT_MOUSE&&r.length>=3){
            cursor_restore64();


            mx64+=(signed char)r.data[1];
            my64+=(signed char)r.data[2];

            if(mx64<0)mx64=0;
            if(my64<0)my64=0;

            if(mx64>=(int)screen->width)
                mx64=screen->width-1;

            if(my64>=(int)screen->height)
                my64=screen->height-1;

            int buttons=r.data[0];

            if((buttons&1)&&!left)
                click64();
            else if((buttons&1)&&dragging64>=0)
                move_window64();

            if(!(buttons&1))
                dragging64=-1;

            if((buttons&2)&&!right)
                right_click64();

            left=buttons&1;
            right=buttons&2;



            cursor_draw64();
        }

        if(r.type==ASTRA_USB_REPORT_KEYBOARD&&
           r.length>=8){

            shift64=(r.data[0]&0x22)!=0;
            ctrl64=(r.data[0]&0x11)!=0;

            for(int i=2;i<8;i++){
                unsigned char u=r.data[i];

                if(u>=4&&!hid_report_has(old_keys,u))
                    usb_usage64(u);
            }

            for(int i=0;i<8;i++)
                old_keys[i]=r.data[i];
        }

        if(r.type==ASTRA_USB_REPORT_K60&&
           r.length>=21&&r.data[0]==1){

            shift64=(r.data[1]&0x22)!=0;
            ctrl64=(r.data[1]&0x11)!=0;

            for(unsigned u=4;u<152;u++){
                unsigned byte=u/8;
                unsigned mask=1u<<(u%8);

                if((r.data[2+byte]&mask)&&
                   !(old_bitmap[byte]&mask))
                    usb_usage64(u);
            }

            for(int i=0;i<19;i++)
                old_bitmap[i]=r.data[2+i];
        }
    }
}

#endif
