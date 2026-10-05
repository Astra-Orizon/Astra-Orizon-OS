/* Astra's bounded, freestanding CSS subset. No host or OS library calls.
 * Supports compound/grouped ASCII selectors, four painted properties and
 * the author cascade. Unsupported selectors are rejected, never broadened.
 * This is not a complete CSS parser or a layout engine. */
#ifndef ASTRA_CSS_H
#define ASTRA_CSS_H
#define ASTRA_CSS_MAX_RULES 64
#define ASTRA_CSS_SELECTOR_SIZE 192
#define ASTRA_CSS_BODY_SIZE 768
typedef struct {
    unsigned int fg, bg;
    unsigned char fg_set, bg_set, bold, hidden;
    unsigned int priority[4];
} astra_css_style;
typedef struct {
    unsigned int value[4];
    unsigned char present, important;
} astra_css_declarations;
typedef struct {
    char selector[ASTRA_CSS_SELECTOR_SIZE];
    astra_css_declarations declarations;
} astra_css_rule;
typedef struct {
    astra_css_rule rules[ASTRA_CSS_MAX_RULES];
    int count, dropped;
} astra_css_sheet;

static int ac_space(char c) {
    return c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\f';
}
static char ac_lower(char c) { return c>='A' && c<='Z' ? (char)(c+32) : c; }
static int ac_len(const char *s) { int n=0; while(s[n]) n++; return n; }
static int ac_equal(const char *a, const char *b, int insensitive) {
    while(*a && *b) {
        if((insensitive?ac_lower(*a):*a)!=(insensitive?ac_lower(*b):*b)) return 0;
        a++; b++;
    }
    return *a==*b;
}
static void ac_trim(char *s) {
    int a=0, n=ac_len(s);
    while(ac_space(s[a])) a++;
    while(n>a && ac_space(s[n-1])) n--;
    int i=0; while(a<n) s[i++]=s[a++]; s[i]=0;
}
static int ac_hex(char c) {
    c=ac_lower(c);
    return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;
}
static int astra_css_color(const char *s, unsigned int *out) {
    static const struct { const char *name; unsigned int rgb; } names[] = {
        {"black",0x000000},{"silver",0xc0c0c0},{"gray",0x808080},
        {"grey",0x808080},{"white",0xffffff},{"maroon",0x800000},
        {"red",0xff0000},{"purple",0x800080},{"fuchsia",0xff00ff},
        {"green",0x008000},{"lime",0x00ff00},{"olive",0x808000},
        {"yellow",0xffff00},{"navy",0x000080},{"blue",0x0000ff},
        {"teal",0x008080},{"aqua",0x00ffff},{"orange",0xffa500}
    };
    int len=ac_len(s);
    if(s[0]=='#' && (len==4 || len==7)) {
        unsigned int rgb=0;
        for(int i=1;i<len;i++) {
            int h=ac_hex(s[i]); if(h<0) return 0;
            rgb=(rgb<<(len==4?8:4))+(unsigned int)(len==4?h*17:h);
        }
        *out=rgb; return 1;
    }
    if(len>=4 && ac_lower(s[0])=='r' && ac_lower(s[1])=='g' &&
       ac_lower(s[2])=='b' && s[3]=='(') {
        int p=4, percent=-1;
        unsigned int rgb=0;
        for(int c=0;c<3;c++) {
            while(ac_space(s[p])) p++;
            int sign=1,n=0,digits=0;
            if(s[p]=='-' || s[p]=='+') { if(s[p]=='-') sign=-1; p++; }
            while(s[p]>='0' && s[p]<='9') {
                if(n<100000) n=n*10+s[p]-'0';
                digits++; p++;
            }
            if(!digits) return 0;
            int pc=s[p]=='%'; if(pc) p++;
            if(percent>=0 && percent!=pc) return 0; percent=pc;
            n*=sign; if(n<0) n=0; if(n>(pc?100:255)) n=pc?100:255;
            if(pc) n=(n*255+50)/100;
            rgb=(rgb<<8)|(unsigned int)n;
            while(ac_space(s[p])) p++;
            if(s[p++]!=(c==2?')':',')) return 0;
        }
        if(s[p]) return 0;
        *out=rgb; return 1;
    }
    for(unsigned int i=0;i<sizeof(names)/sizeof(names[0]);i++)
        if(ac_equal(s,names[i].name,1)) { *out=names[i].rgb; return 1; }
    return 0;
}
static int ac_ident_start(char c) {
    return (c>='a'&&c<='z') || (c>='A'&&c<='Z') || c=='_';
}
static int ac_ident_char(char c) {
    return ac_ident_start(c) || (c>='0'&&c<='9') || c=='-';
}
static int ac_ident(const char *s,int *p,char *out) {
    int n=0;
    if(!(ac_ident_start(s[*p]) || (s[*p]=='-' &&
         (ac_ident_start(s[*p+1]) || s[*p+1]=='-')))) return 0;
    while(ac_ident_char(s[*p])) out[n++]=s[(*p)++];
    out[n]=0; return n>0;
}
static int ac_class(const char *classes,const char *name) {
    int p=0;
    while(classes[p]) {
        while(ac_space(classes[p])) p++;
        int start=p;
        while(classes[p] && !ac_space(classes[p])) p++;
        int n=p-start, i=0;
        while(i<n && name[i] && classes[start+i]==name[i]) i++;
        if(i==n && name[i]==0 && n) return 1;
    }
    return 0;
}
/* Return -1 for any invalid/unsupported selector in the entire list,
 * 0 for no match, otherwise highest matching specificity plus one.
 * A selector list must not lend an unmatched ID's weight to a class. */
static int ac_selector(const char *s,const char *tag,const char *id,const char *classes) {
    int p=0,best=0;
    for(;;) {
        while(ac_space(s[p])) p++;
        unsigned int specificity=0; int matched=1, any=0;
        char ident[ASTRA_CSS_SELECTOR_SIZE];
        if(s[p]=='*') { p++; any=1; }
        else if(s[p]!='.' && s[p]!='#') {
            if(!ac_ident(s,&p,ident)) return -1;
            any=1; specificity++;
            if(!ac_equal(ident,tag,1)) matched=0;
        }
        while(s[p]=='.' || s[p]=='#') {
            char kind=s[p++];
            if(!ac_ident(s,&p,ident)) return -1;
            any=1; specificity+=kind=='#'?65536u:256u;
            if(kind=='#' ? !ac_equal(ident,id,0) : !ac_class(classes,ident)) matched=0;
        }
        if(!any) return -1;
        while(ac_space(s[p])) p++;
        if(s[p] && s[p]!=',') return -1;
        if(matched && (int)specificity+1>best) best=(int)specificity+1;
        if(!s[p]) return best;
        p++;
    }
}
static void ac_declaration(char *text,astra_css_declarations *d) {
    int colon=0; while(text[colon] && text[colon]!=':') colon++;
    if(!text[colon]) return;
    text[colon]=0;
    char *value=text+colon+1; ac_trim(text); ac_trim(value);
    int imp=0, n=ac_len(value), bang=n;
    while(bang>0 && value[bang-1]!='!') bang--;
    if(bang>0) {
        char *suffix=value+bang; ac_trim(suffix);
        if(!ac_equal(suffix,"important",1)) return;
        value[bang-1]=0; ac_trim(value); imp=1;
    }
    unsigned int v=0; int prop=-1;
    if(ac_equal(text,"color",1)) {
        if(astra_css_color(value,&v)) prop=0;
    } else if(ac_equal(text,"background",1) || ac_equal(text,"background-color",1)) {
        if(ac_equal(value,"transparent",1)) { prop=1; v=0x1000000u; }
        else if(astra_css_color(value,&v)) prop=1;
    } else if(ac_equal(text,"font-weight",1)) {
        if(ac_equal(value,"normal",1) || ac_equal(value,"400",0)) { prop=2; v=0; }
        else if(ac_equal(value,"bold",1) || ac_equal(value,"700",0)) { prop=2; v=1; }
    } else if(ac_equal(text,"display",1)) {
        if(ac_equal(value,"none",1)) { prop=3; v=1; }
        else if(ac_equal(value,"block",1) || ac_equal(value,"inline",1) ||
                ac_equal(value,"inline-block",1)) { prop=3; v=0; }
    }
    if(prop<0) return;
    unsigned int bit=1u<<prop;
    if((d->important&bit) && !imp) return;
    d->present|=(unsigned char)bit;
    if(imp) d->important|=(unsigned char)bit;
    d->value[prop]=v;
}
/* Balanced strings/parentheses keep unsupported values from becoming rules.
 * Comment removal does not concatenate adjacent tokens. Oversize declarations
 * are discarded in full, while the next declaration can still be read. */
static void ac_declarations(const char *s,int len,astra_css_declarations *d) {
    d->present=d->important=0;
    for(int k=0;k<4;k++) d->value[k]=0;
    char text[ASTRA_CSS_BODY_SIZE]; int n=0,overflow=0,depth=0; char quote=0;
    for(int i=0;i<=len;i++) {
        char c=i<len?s[i]:0;
        if(i<len && !quote && c=='/' && i+1<len && s[i+1]=='*') {
            i+=2; while(i+1<len && !(s[i]=='*' && s[i+1]=='/')) i++;
            if(i+1>=len) break;
            i++; c=' ';
        } else if(quote) {
            if(c=='\\' && i+1<len) {
                if(n+2<(int)sizeof(text)) { text[n++]=c; text[n++]=s[++i]; }
                else { overflow=1; i++; }
                continue;
            }
            if(c==quote) quote=0;
        } else if(c=='"' || c=='\'') quote=c;
        else if(c=='(') depth++;
        else if(c==')') { if(depth) depth--; else overflow=1; }
        if((c==';' && !quote && !depth) || i==len) {
            text[n]=0;
            if(!overflow && !quote && !depth) ac_declaration(text,d);
            n=overflow=0;
        } else if(n<(int)sizeof(text)-1) text[n++]=c;
        else overflow=1;
    }
}
static void astra_css_reset(astra_css_sheet *sheet) { sheet->count=sheet->dropped=0; }
static void astra_css_parse(astra_css_sheet *sheet,const char *s,int len) {
    int i=0;
    while(i<len) {
        char sel[ASTRA_CSS_SELECTOR_SIZE]; int n=0,overflow=0; char quote=0;
        while(i<len) {
            char c=s[i++];
            if(!quote && c=='/' && i<len && s[i]=='*') {
                i++; while(i+1<len && !(s[i]=='*' && s[i+1]=='/')) i++;
                if(i+1>=len) return;
                i+=2; c=' ';
            } else if(quote) {
                if(c=='\\' && i<len) { overflow=1; i++; continue; }
                if(c==quote) quote=0;
            } else if(c=='"' || c=='\'') quote=c;
            if(!quote && c=='{') break;
            if(!quote && c==';') { n=overflow=0; continue; } /* skip at-rule statement */
            if(n<(int)sizeof(sel)-1) sel[n++]=c; else overflow=1;
        }
        if(i==0 || s[i-1]!='{') return;
        sel[n]=0; ac_trim(sel);
        int start=i,depth=1,nested=0; quote=0;
        while(i<len && depth) {
            char c=s[i++];
            if(quote) {
                if(c=='\\' && i<len) i++;
                else if(c==quote) quote=0;
            } else if(c=='/' && i<len && s[i]=='*') {
                i++; while(i+1<len && !(s[i]=='*' && s[i+1]=='/')) i++;
                if(i+1>=len) return;
                i+=2;
            } else if(c=='"' || c=='\'') quote=c;
            else if(c=='{') { depth++; nested=1; }
            else if(c=='}') depth--;
        }
        if(depth) return;
        if(overflow || nested || ac_selector(sel,"","","")<0) { sheet->dropped++; continue; }
        if(sheet->count==ASTRA_CSS_MAX_RULES) { sheet->dropped++; continue; }
        astra_css_rule *r=&sheet->rules[sheet->count++];
        for(int k=0;k<=ac_len(sel);k++) r->selector[k]=sel[k];
        ac_declarations(s+start,i-start-1,&r->declarations);
    }
}
static void ac_apply(const astra_css_declarations *d,unsigned int specificity,astra_css_style *st) {
    for(int p=0;p<4;p++) if(d->present&(1u<<p)) {
        unsigned int rank=specificity|((d->important&(1u<<p))?0x80000000u:0u);
        if(rank<st->priority[p]) continue;
        st->priority[p]=rank;
        if(p==0) { st->fg=d->value[p]; st->fg_set=1; }
        if(p==1) { st->bg=d->value[p]&0xffffffu; st->bg_set=d->value[p]!=0x1000000u; }
        if(p==2) st->bold=(unsigned char)d->value[p];
        if(p==3) st->hidden=(unsigned char)d->value[p];
    }
}
static void astra_css_apply(const astra_css_sheet *sheet,const char *tag,const char *id,
                            const char *classes,astra_css_style *st) {
    for(int i=0;i<sheet->count;i++) {
        int rank=ac_selector(sheet->rules[i].selector,tag,id,classes);
        if(rank>0) ac_apply(&sheet->rules[i].declarations,(unsigned int)rank,st);
    }
}
static void astra_css_inline(const char *s,astra_css_style *st) {
    astra_css_declarations d; ac_declarations(s,ac_len(s),&d);
    ac_apply(&d,0x01000000u,st);
}
#endif
