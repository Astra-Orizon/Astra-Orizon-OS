#ifndef ASTRA_CSS_CASES_H
#define ASTRA_CSS_CASES_H
/* Shared by a host sanitizer test and the real i386 Astra kernel test.
 * No host runtime is used by the guest version. */
static int astra_css_cases(void (*report)(const char *,int)) {
    static astra_css_sheet sheet;
    struct testcase {
        const char *name,*css,*tag,*id,*classes,*inline_css;
        unsigned int fg,bg;
        int bg_set,bold,hidden;
    };
    static const struct testcase cases[]={
        {"type selector","p{color:red}","P","","","",0xff0000,0,0,0,0},
        {"class token list",".notice{color:blue}","p","","box notice active","",0x0000ff,0,0,0,0},
        {"class is case sensitive",".Notice{color:red}","p","","notice","",0x123456,0,0,0,0},
        {"ID is case sensitive","#Note{color:red}","p","note","","",0x123456,0,0,0,0},
        {"compound selector","p.notice.active#note{color:lime}","p","note","active notice","",0x00ff00,0,0,0,0},
        {"compound must all match","p.notice.active{color:red}","p","","notice","",0x123456,0,0,0,0},
        {"grouped selectors","h1, p.notice, button{color:teal}","p","","notice","",0x008080,0,0,0,0},
        {"universal selector","*{color:navy}","p","","","",0x000080,0,0,0,0},
        {"ID beats later class","#note{color:red}.notice{color:blue}","p","note","notice","",0xff0000,0,0,0,0},
        {"class beats later tag",".notice{color:red}p{color:blue}","p","","notice","",0xff0000,0,0,0,0},
        {"equal specificity source order",".a{color:red}.b{color:blue}","p","","a b","",0x0000ff,0,0,0,0},
        {"group uses matching specificity","#absent,.a{color:red}.b{color:blue}","p","","a b","",0x0000ff,0,0,0,0},
        {"cascade is per property","#n{color:red}p{color:blue;background:black}","p","n","","",0xff0000,0,1,0,0},
        {"inline beats normal ID","#n{color:red}","p","n","","color:green",0x008000,0,0,0,0},
        {"important beats normal inline","p{color:red!important}","p","","","color:blue",0xff0000,0,0,0,0},
        {"inline important wins","p{color:red!important}","p","","","color:blue ! IMPORTANT",0x0000ff,0,0,0,0},
        {"important declaration persists","p{color:red!important;color:blue}","p","","","",0xff0000,0,0,0,0},
        {"later important declaration wins","p{color:red!important;color:blue!important}","p","","","",0x0000ff,0,0,0,0},
        {"three digit hex","p{color:#1aF}","p","","","",0x11aaff,0,0,0,0},
        {"six digit hex","p{color:#102030}","p","","","",0x102030,0,0,0,0},
        {"integer rgb","p{color:rgb(12, 34, 56)}","p","","","",0x0c2238,0,0,0,0},
        {"integer percentage rgb","p{color:rgb(100%, 50%, 0%)}","p","","","",0xff8000,0,0,0,0},
        {"rgb clamping","p{color:rgb(-20,999,0)}","p","","","",0x00ff00,0,0,0,0},
        {"invalid colour preserves prior","p{color:red;color:#fffgarbage}","p","","","",0xff0000,0,0,0,0},
        {"mixed rgb units rejected","p{color:rgb(1%,2,3)}","p","","","",0x123456,0,0,0,0},
        {"comments","/*x*/p/*y*/{color:/*z*/red;/*end*/}","p","","","",0xff0000,0,0,0,0},
        {"malformed declaration recovery","p{broken;color:red;unknown:thing;background:#000}","p","","","",0xff0000,0,1,0,0},
        {"normal clears bold","p{font-weight:bold}p{font-weight:normal}","p","","","",0x123456,0,0,0,0},
        {"display can be restored","p{display:none}p{display:block}","p","","","",0x123456,0,0,0,0},
        {"hidden important","p{display:none!important}","p","","","display:inline",0x123456,0,0,0,1},
        {"transparent background resets","p{background:red}p{background:transparent}","p","","","",0x123456,0,0,0,0},
        {"unsupported selector not broadened","p:hover{color:red}","p","","","",0x123456,0,0,0,0},
        {"invalid selector poisons list","p, p:hover{color:red}","p","","","",0x123456,0,0,0,0},
        {"descendant unsupported","div p{color:red}","p","","","",0x123456,0,0,0,0},
        {"at-rule block stays isolated","@media print{p{color:red}}p{color:blue}","p","","","",0x0000ff,0,0,0,0},
        {"quoted braces stay in value","p{unknown:\"};color:red\";color:blue}","p","","","",0x0000ff,0,0,0,0},
        {"truncated block discarded","p{color:red","p","","","",0x123456,0,0,0,0},
        {"empty declaration safe","p{; ; ;color:blue;;}","p","","","",0x0000ff,0,0,0,0}
    };
    int failed=0;
    for(unsigned int i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
        const struct testcase *c=&cases[i];
        astra_css_style st={0}; st.fg=0x123456; st.fg_set=1;
        astra_css_reset(&sheet);
        astra_css_parse(&sheet,c->css,ac_len(c->css));
        astra_css_apply(&sheet,c->tag,c->id,c->classes,&st);
        astra_css_inline(c->inline_css,&st);
        int ok=st.fg==c->fg && st.bg==c->bg && st.bg_set==c->bg_set &&
               st.bold==c->bold && st.hidden==c->hidden;
        report(c->name,ok); if(!ok) failed++;
    }
    char large[2048]; int n=0;
    for(int i=0;i<80;i++) {
        const char *r="p{color:red}";
        for(int j=0;r[j];j++) large[n++]=r[j];
    }
    astra_css_reset(&sheet); astra_css_parse(&sheet,large,n);
    int ok=sheet.count==ASTRA_CSS_MAX_RULES && sheet.dropped==16;
    report("rule capacity bounded",ok); if(!ok) failed++;
    n=0; for(int i=0;i<240;i++) large[n++]='p';
    const char *tail="{color:red}p{color:blue}";
    for(int i=0;tail[i];i++) large[n++]=tail[i];
    astra_css_reset(&sheet); astra_css_parse(&sheet,large,n);
    astra_css_style st={0}; astra_css_apply(&sheet,"p","","",&st);
    ok=sheet.count==1 && sheet.dropped==1 && st.fg==0x0000ff;
    report("oversize selector recovery",ok); if(!ok) failed++;
    n=0; const char *head="p{unknown:";
    for(int i=0;head[i];i++) large[n++]=head[i];
    for(int i=0;i<1000;i++) large[n++]='x';
    tail=";color:lime}";
    for(int i=0;tail[i];i++) large[n++]=tail[i];
    astra_css_reset(&sheet); astra_css_parse(&sheet,large,n);
    astra_css_style st2={0}; astra_css_apply(&sheet,"p","","",&st2);
    ok=st2.fg==0x00ff00;
    report("oversize declaration recovery",ok); if(!ok) failed++;
    return failed;
}
#endif
