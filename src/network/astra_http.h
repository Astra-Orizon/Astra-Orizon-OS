#ifndef ASTRA_HTTP_H
#define ASTRA_HTTP_H
/* HTTP/1 framing, bounded and independent of transport. No decompression. */
static int ah_eq(const unsigned char*a,unsigned int n,const char*b){
    unsigned int i=0;for(;i<n&&b[i];i++){unsigned char c=a[i];if(c>='A'&&c<='Z')c+=32;if(c!=(unsigned char)b[i])return 0;}return i==n&&!b[i];
}
/* 1 complete; 2 close-delimited; 0 incomplete; -1 invalid or unsupported.
 * Dechunk only after a complete message is available (decode != 0). */
static int ah_frame(unsigned char*d,unsigned int *length,int decode){
    unsigned int len=*length,body=0;
    for(unsigned int i=0;i+3<len;i++)if(d[i]==13&&d[i+1]==10&&d[i+2]==13&&d[i+3]==10){body=i+4;break;}
    if(!body)return len>16384?-1:0;
    if(len<12||d[0]!='H'||d[1]!='T'||d[2]!='T'||d[3]!='P'||d[4]!='/')return -1;
    unsigned int pos=0,cl=0;int have_cl=0,chunk=0;
    while(pos+1<body&&!(d[pos]==13&&d[pos+1]==10))pos++;pos+=2;
    while(pos+2<body){unsigned int end=pos;while(end+1<body&&!(d[end]==13&&d[end+1]==10))end++;
        unsigned int colon=pos;while(colon<end&&d[colon]!=':')colon++;if(colon==end)return -1;
        unsigned int v=colon+1,ve=end;while(v<ve&&(d[v]==' '||d[v]==9))v++;while(ve>v&&(d[ve-1]==' '||d[ve-1]==9))ve--;
        if(ah_eq(d+pos,colon-pos,"content-length")){
            if(have_cl||v==ve)return -1;have_cl=1;
            for(unsigned int i=v;i<ve;i++){if(d[i]<'0'||d[i]>'9'||cl>214748364u)return -1;cl=cl*10+d[i]-'0';}
        }else if(ah_eq(d+pos,colon-pos,"transfer-encoding")){
            if(chunk||!ah_eq(d+v,ve-v,"chunked"))return -1;chunk=1;
        }else if(ah_eq(d+pos,colon-pos,"content-encoding")&&!ah_eq(d+v,ve-v,"identity"))return -1;
        pos=end+2;
    }
    if(chunk&&have_cl)return -1;
    if(!chunk)return have_cl?(cl<=len-body?1:0):2;
    unsigned int read=body,write=body;
    for(;;){unsigned int size=0,digits=0;
        while(read<len){unsigned char c=d[read];unsigned int h;
            if(c>='0'&&c<='9')h=c-'0';else if(c>='a'&&c<='f')h=c-'a'+10;else if(c>='A'&&c<='F')h=c-'A'+10;else break;
            if(size>0x0fffffffu)return -1;size=size*16+h;digits++;read++;}
        if(read==len)return 0;if(!digits)return -1;
        if(d[read]==';'){while(read<len&&d[read]!=13)read++;}
        if(read+2>len)return 0;if(d[read]!=13||d[read+1]!=10)return -1;read+=2;
        if(!size){ /* Trailer section ends with an empty line. */
            for(;;){if(read+2>len)return 0;
                if(d[read]==13&&d[read+1]==10){if(decode){*length=write;d[write]=0;}return 1;}
                while(read+1<len&&!(d[read]==13&&d[read+1]==10))read++;
                if(read+2>len)return 0;read+=2;}
        }
        if(size>len-read||len-read-size<2)return 0;
        if(d[read+size]!=13||d[read+size+1]!=10)return -1;
        if(decode)for(unsigned int i=0;i<size;i++)d[write+i]=d[read+i];
        write+=size;read+=size+2;
    }
}
#endif
