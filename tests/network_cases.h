#ifndef ASTRA_NETWORK_CASES_H
#define ASTRA_NETWORK_CASES_H
static int network_cases(void(*report)(const char*,int)){
    int failed=0;
#define CHECK(name,expr) do { int ok=!!(expr); report(name,ok); if(!ok)failed++; }while(0)
    unsigned char d[512]={0x12,0x34,0x81,0x80,0,1,0,1,0,0,0,0,1,'a',4,'t','e','s','t',0,0,1,0,1,
        0xc0,12,0,1,0,1,0,0,0,60,0,4,1,2,3,4};
    char alias[254];unsigned int ip=0;
    CHECK("DNS matching compressed answer",ad_answer(d,40,0x1234,"a.test",&ip,alias)==1&&ip==0x01020304);
    CHECK("DNS rejects mismatched question",!ad_answer(d,40,0x1234,"b.test",&ip,alias));
    CHECK("DNS rejects unrelated transaction",!ad_answer(d,40,0x4321,"a.test",&ip,alias));
    d[25]=24;CHECK("DNS rejects compression loop",!ad_answer(d,40,0x1234,"a.test",&ip,alias));d[25]=12;
    CHECK("DNS rejects short RDATA",!ad_answer(d,39,0x1234,"a.test",&ip,alias));
    d[2]|=2;CHECK("DNS requests TCP on truncation",ad_answer(d,24,0x1234,"a.test",&ip,alias)==-1);d[2]&=~2;
    d[27]=5;d[35]=4;d[36]=1;d[37]='b';d[38]=0xc0;d[39]=14;
    CHECK("DNS follows CNAME-only answer",ad_answer(d,40,0x1234,"a.test",&ip,alias)==2&&ad_equal(alias,"b.test"));
    CHECK("IPv4 literal",ad_ipv4("10.0.2.2")==0x0a000202);
    CHECK("Invalid IPv4 literal",!ad_ipv4("256.1.2.3")&&!ad_ipv4("1.2.3.4x"));
    unsigned char message[512]="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;foo=x\r\nhello\r\n6\r\n world\r\n0\r\nX-Test: yes\r\n\r\n";
    unsigned int len=sizeof("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;foo=x\r\nhello\r\n6\r\n world\r\n0\r\nX-Test: yes\r\n\r\n")-1;
    CHECK("HTTP chunked complete",ah_frame(message,&len,0)==1);
    CHECK("HTTP dechunk",ah_frame(message,&len,1)==1&&len==58&&message[47]=='h'&&message[57]=='d');
    unsigned char short_body[]="HTTP/1.0 200 OK\r\nContent-Length: 20\r\n\r\nshort";len=sizeof(short_body)-1;
    CHECK("HTTP detects truncated body",ah_frame(short_body,&len,0)==0);
    unsigned char compressed[]="HTTP/1.0 200 OK\r\nContent-Encoding: gzip\r\n\r\nx";len=sizeof(compressed)-1;
    CHECK("HTTP rejects unsupported encoding",ah_frame(compressed,&len,0)==-1);
    unsigned char ambiguous[]="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n0\r\n\r\n";len=sizeof(ambiguous)-1;
    CHECK("HTTP rejects ambiguous framing",ah_frame(ambiguous,&len,0)==-1);
#undef CHECK
    return failed;
}
#endif
