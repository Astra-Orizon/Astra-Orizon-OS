#ifndef ASTRA_DNS_H
#define ASTRA_DNS_H
/* Bounded RFC 1035 wire decoder, shared by the native resolver and tests. */
static unsigned int ad16(const unsigned char *p) { return (unsigned int)p[0]*256+p[1]; }
static int ad_equal(const char *a,const char *b) {
    while(*a&&*b){unsigned char x=*a++,y=*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}
    return !*a&&!*b;
}
static int ad_name(const unsigned char *d,unsigned int len,unsigned int *pos,char out[254]) {
    unsigned int p=*pos,n=0,end=0,steps=0;
    while(p<len&&steps++<256){unsigned int c=d[p++];
        if(!c){out[n]=0;*pos=end?end:p;return 1;}
        if((c&192)==192){if(p>=len)return 0;unsigned int target=((c&63)<<8)|d[p++];
            if(target>=p-2)return 0; /* compression pointers refer backwards */
            if(!end)end=p;p=target;continue;}
        if(c>63||c>len-p||n+c+(n!=0)>253)return 0;
        if(n)out[n++]='.';
        while(c--){unsigned char ch=d[p++];if(!ch||ch=='.')return 0;out[n++]=(char)ch;}
    }return 0;
}
/* 1 = address, 2 = alias requiring another query, -1 = truncated, 0 = invalid/no data. */
static int ad_answer(const unsigned char*d,unsigned int len,unsigned int id,const char*host,unsigned int*ip,char alias[254]) {
    char q[254],owner[254],target[254];unsigned int p=12;
    if(len<12||ad16(d)!=id||(d[2]&0xf8)!=0x80||(d[3]&15)||ad16(d+4)!=1)return 0;
    if(!ad_name(d,len,&p,q)||p+4>len||!ad_equal(q,host)||ad16(d+p)!=1||ad16(d+p+2)!=1)return 0;
    if(d[2]&2)return -1;p+=4;unsigned int start=p,count=ad16(d+6);alias[0]=0;
    for(unsigned int hop=0;hop<8;hop++){
        int changed=0;p=start;
        for(unsigned int r=0;r<count;r++){
            if(!ad_name(d,len,&p,owner)||p+10>len)return 0;
            unsigned int type=ad16(d+p),cls=ad16(d+p+2),size=ad16(d+p+8);p+=10;
            if(size>len-p)return 0;
            if(cls==1&&ad_equal(owner,q)){
                if(type==1&&size==4){*ip=((unsigned int)d[p]<<24)|((unsigned int)d[p+1]<<16)|((unsigned int)d[p+2]<<8)|d[p+3];return *ip?1:0;}
                if(type==5){unsigned int cp=p;if(!ad_name(d,len,&cp,target)||cp!=p+size||ad_equal(q,target))return 0;
                    unsigned int i=0;do{q[i]=alias[i]=target[i];}while(target[i++]);changed=1;break;}
            }p+=size;
        }if(!changed)return alias[0]?2:0;
    }return 0;
}
static unsigned int ad_ipv4(const char*s){
    unsigned int ip=0;
    for(int i=0;i<4;i++){unsigned int n=0,digits=0;while(*s>='0'&&*s<='9'){n=n*10+(*s++-'0');if(++digits>3||n>255)return 0;}
        if(!digits||(i<3&&*s++!='.'))return 0;ip=(ip<<8)|n;}
    return *s?0:ip;
}
#endif
