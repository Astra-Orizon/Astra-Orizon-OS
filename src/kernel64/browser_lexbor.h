
#include "lexbor/style/html/interfaces/document.h"
#include "lexbor/style/dom/interfaces/element.h"
#include "lexbor/css/property.h"
#include "lexbor/css/value.h"

#include "lexbor/dom/interfaces/element.h"
#include "lexbor/html/parser.h"
#include "lexbor/html/interfaces/document.h"
#include "lexbor/dom/interfaces/node.h"

static unsigned int html_out64;

typedef struct {
    char data[128];
    unsigned int length;
} css_text64;

static lxb_status_t css_collect64(
    const lxb_char_t *data,size_t length,void *ctx){

    css_text64 *t=(css_text64 *)ctx;

    if(length>=sizeof(t->data)-t->length)
        return LXB_STATUS_ERROR;

    for(size_t i=0;i<length;i++)
        t->data[t->length++]=data[i];

    t->data[t->length]=0;

    return LXB_STATUS_OK;
}

static int css_hex64(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}

static unsigned int css_colour64(
    const lxb_css_value_color_t *value,
    unsigned int fallback){

    if(!value)return fallback;

    css_text64 t={{0},0};

    if(lxb_css_value_color_serialize(
        value,css_collect64,&t)!=LXB_STATUS_OK)
        return fallback;

    if(t.data[0]=='#' &&
       (t.length==4 || t.length==7)){

        unsigned int v=0;

        for(unsigned int i=1;i<t.length;i++){
            int h=css_hex64(t.data[i]);
            if(h<0)return fallback;
            v=(v<<4)|(unsigned int)h;
        }

        if(t.length==4)
            return RGB(
                ((v>>8)&15)*17,
                ((v>>4)&15)*17,
                (v&15)*17);

        return RGB(
            (v>>16)&255,
            (v>>8)&255,
            v&255);
    }

    if(!strcmp(t.data,"black"))return RGB(0,0,0);
    if(!strcmp(t.data,"white"))return RGB(255,255,255);
    if(!strcmp(t.data,"red"))return RGB(255,0,0);
    if(!strcmp(t.data,"blue"))return RGB(0,0,255);
    if(!strcmp(t.data,"green"))return RGB(0,128,0);
    if(!strcmp(t.data,"yellow"))return RGB(255,255,0);
    if(!strcmp(t.data,"gray"))return RGB(128,128,128);
    if(!strcmp(t.data,"grey"))return RGB(128,128,128);
    if(!strcmp(t.data,"purple"))return RGB(128,0,128);
    if(!strcmp(t.data,"orange"))return RGB(255,165,0);

    return fallback;
}



static void html_newline64(void){
    if(html_out64 &&
       browser_page64[html_out64-1]!='\n' &&
       html_out64<sizeof(browser_page64)-1){

        browser_page64[html_out64]='\n';
        browser_link64[html_out64]=0;
        browser_style64[html_out64++]=0;
    }
}

static void html_text64(
    const unsigned char *text,
    size_t length,
    
unsigned char style,unsigned short link,
unsigned int fg,unsigned int bg){


    for(size_t i=0;i<length &&
        html_out64<sizeof(browser_page64)-1;i++){

        unsigned char c=text[i];

        if(c==9||c==10||c==13)c=' ';

        if(c==' '&&(!html_out64||
           browser_page64[html_out64-1]==' '||
           browser_page64[html_out64-1]=='\n'))
            continue;

        if(c>=32&&c<127){
            browser_page64[html_out64]=c;
            
            browser_fg64[html_out64]=fg;
            browser_bg64[html_out64]=bg;
            browser_link64[html_out64]=link;
            browser_style64[html_out64++]=style;
        }
    }
}


static int css_pixels64(
    const lxb_css_value_length_percentage_t *value){

    if(!value)return 0;

    css_text64 t={{0},0};

    if(lxb_css_value_length_percentage_sr(
        value,css_collect64,&t)!=LXB_STATUS_OK)
        return 0;

    unsigned int i=0;
    int n=0;

    while(t.data[i]>='0'&&t.data[i]<='9'){
        n=n*10+t.data[i++]-'0';
        if(n>1440)return 1440;
    }

    if(t.data[i]=='.'){
        i++;
        while(t.data[i]>='0'&&t.data[i]<='9')i++;
    }

    if(!strcmp(t.data+i,"px"))return n;
    if(!strcmp(t.data+i,"em"))return n*16;
    if(!strcmp(t.data+i,"rem"))return n*16;

    return 0;
}

static void html_spacing64(int pixels){
    if(pixels<=0)return;

    int rows=(pixels+9)/18;
    if(rows>12)rows=12;

    while(rows-- && html_out64<sizeof(browser_page64)-1){
        browser_page64[html_out64]='\n';
        browser_link64[html_out64]=0;
        browser_style64[html_out64]=0;
        browser_fg64[html_out64]=0xffffffffu;
        browser_bg64[html_out64]=0xffffffffu;
        html_out64++;
    }
}

static void html_indent64(int pixels,
    unsigned int fg,unsigned int bg){

    int spaces=(pixels+4)/9;
    if(spaces>40)spaces=40;

    while(spaces-- && html_out64<sizeof(browser_page64)-1){
        browser_page64[html_out64]=' ';
        browser_link64[html_out64]=0;
        browser_style64[html_out64]=0;
        browser_fg64[html_out64]=fg;
        browser_bg64[html_out64]=bg;
        html_out64++;
    }
}


static void html_form_attr64(
    lxb_dom_element_t *el,const char *name,
    char *out,unsigned int capacity){

    size_t length=0,n=0;
    while(name[n])n++;

    const lxb_char_t *v=
        lxb_dom_element_get_attribute(
            el,(const lxb_char_t *)name,n,&length);

    if(!v)length=0;
    if(length>=capacity)length=capacity-1;

    for(size_t i=0;i<length;i++)
        out[i]=v[i];

    out[length]=0;
}

static void html_control64(
    unsigned short id,const char *label,
    unsigned int width){

    html_newline64();

    for(unsigned int i=0;
        i<width && html_out64<sizeof(browser_page64)-1;
        i++){

        browser_page64[html_out64]=
            label && *label?*label++:' ';

        browser_link64[html_out64]=id;
        browser_style64[html_out64]=0;
        browser_fg64[html_out64]=RGB(20,25,32);
        browser_bg64[html_out64]=RGB(255,255,255);
        html_out64++;
    }

    html_newline64();
}

static void html_walk64(
    lxb_dom_node_t *node,
    unsigned char style,
    
unsigned int depth,unsigned short link,
unsigned int fg,unsigned int bg){


    if(depth>128)return;

    for(;node;node=node->next){

        if(html_out64>=sizeof(browser_page64)-1)
            return;

        unsigned char current=style;
        unsigned short current_link=link;
        unsigned int current_fg=fg;
        unsigned int current_bg=bg;

        int block=0;
        int top=0,bottom=0,left=0;
        int display_override=-1;

        if(node->type==LXB_DOM_NODE_TYPE_ELEMENT){

            
            lxb_dom_element_t *el=
                (lxb_dom_element_t *)node;

            const lxb_css_property_display_t *display=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_DISPLAY);

            if(display && display->a==LXB_CSS_VALUE_NONE)
                continue;

            const lxb_css_value_color_t *foreground=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_COLOR);

            const lxb_css_value_color_t *background=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_BACKGROUND_COLOR);

            current_fg=css_colour64(foreground,fg);
            current_bg=css_colour64(background,bg);


            const lxb_css_property_margin_t *margin=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_MARGIN);

            const lxb_css_property_padding_t *padding=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_PADDING);

            if(margin){
                top+=css_pixels64(&margin->top);
                bottom+=css_pixels64(&margin->bottom);
                left+=css_pixels64(&margin->left);
            }

            if(padding){
                top+=css_pixels64(&padding->top);
                bottom+=css_pixels64(&padding->bottom);
                left+=css_pixels64(&padding->left);
            }

            if(display){
                css_text64 d={{0},0};

                if(lxb_css_property_display_serialize(
                    display,css_collect64,&d)==LXB_STATUS_OK){

                    if(!strcmp(d.data,"block") ||
                       !strcmp(d.data,"flex") ||
                       !strcmp(d.data,"grid") ||
                       !strcmp(d.data,"list-item"))
                        display_override=1;

                    if(!strcmp(d.data,"inline") ||
                       !strcmp(d.data,"inline-block"))
                        display_override=0;
                }
            }


            const lxb_css_property_margin_top_t *margin_top=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_MARGIN_TOP);

            if(margin_top)
                top+=css_pixels64(margin_top);

            const lxb_css_property_margin_bottom_t *margin_bottom=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_MARGIN_BOTTOM);

            if(margin_bottom)
                bottom+=css_pixels64(margin_bottom);

            const lxb_css_property_margin_left_t *margin_left=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_MARGIN_LEFT);

            if(margin_left)
                left+=css_pixels64(margin_left);

            const lxb_css_property_padding_top_t *padding_top=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_PADDING_TOP);

            if(padding_top)
                top+=css_pixels64(padding_top);

            const lxb_css_property_padding_bottom_t *padding_bottom=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_PADDING_BOTTOM);

            if(padding_bottom)
                bottom+=css_pixels64(padding_bottom);

            const lxb_css_property_padding_left_t *padding_left=
                lxb_dom_element_css_property_by_id(
                    el,LXB_CSS_PROPERTY_PADDING_LEFT);

            if(padding_left)
                left+=css_pixels64(padding_left);


            if(node->local_name==LXB_TAG_FORM &&
               !form_ready64){

                char method[16];

                html_form_attr64(el,"method",
                    method,sizeof(method));

                if(!method[0] ||
                   !strcmp(method,"get") ||
                   !strcmp(method,"GET")){

                    html_form_attr64(el,"action",
                        form_action64,sizeof(form_action64));

                    form_ready64=1;
                }
            }

            if(node->local_name==LXB_TAG_INPUT &&
               form_ready64){

                char type[32];

                html_form_attr64(el,"type",
                    type,sizeof(type));

                if(!form_name64[0] &&
                   (!type[0] ||
                    !strcmp(type,"text") ||
                    !strcmp(type,"search"))){

                    html_form_attr64(el,"name",
                        form_name64,sizeof(form_name64));

                    if(form_name64[0]){
                        html_form_attr64(el,"value",
                            form_value64,sizeof(form_value64));

                        html_control64(FORM_FIELD64,0,32);
                    }
                }

                if(!strcmp(type,"submit")){
                    char label[32];

                    html_form_attr64(el,"value",
                        label,sizeof(label));

                    html_control64(FORM_SUBMIT64,
                        label[0]?label:"Submit",20);
                }

                continue;
            }

            if(node->local_name==LXB_TAG_BUTTON &&
               form_ready64 && form_name64[0]){

                char type[32];

                html_form_attr64(el,"type",
                    type,sizeof(type));

                if(!type[0] || !strcmp(type,"submit")){
                    html_control64(FORM_SUBMIT64,"Submit",20);
                    continue;
                }
            }

            switch(node->local_name){

                case LXB_TAG_SCRIPT:
                case LXB_TAG_STYLE:
                case LXB_TAG_HEAD:
                case LXB_TAG_TEMPLATE:
                case LXB_TAG_SVG:
                    continue;

                case LXB_TAG_H1:
                case LXB_TAG_H2:
                case LXB_TAG_H3:
                case LXB_TAG_H4:
                case LXB_TAG_H5:
                case LXB_TAG_H6:
                    current=1;
                    block=1;
                    break;

                case LXB_TAG_A:{
                    current=2;
                    size_t length=0;

                    const lxb_char_t *href=
                        lxb_dom_element_get_attribute(
                            (lxb_dom_element_t *)node,
                            (const lxb_char_t *)"href",
                            4,&length);

                    if(href && length && length<256 &&
                       browser_links64<BROWSER_MAX_LINKS64){

                        unsigned int id=browser_links64++;

                        for(size_t j=0;j<length;j++)
                            browser_href64[id][j]=href[j];

                        browser_href64[id][length]=0;
                        current_link=id+1;
                    }

                    break;
                }

                case LXB_TAG_B:
                case LXB_TAG_STRONG:
                    current=3;
                    break;

                case LXB_TAG_BR:
                    html_newline64();
                    continue;

                case LXB_TAG_P:
                case LXB_TAG_DIV:
                case LXB_TAG_SECTION:
                case LXB_TAG_ARTICLE:
                case LXB_TAG_HEADER:
                case LXB_TAG_FOOTER:
                case LXB_TAG_NAV:
                case LXB_TAG_MAIN:
                case LXB_TAG_LI:
                case LXB_TAG_TR:
                case LXB_TAG_PRE:
                    block=1;
                    break;

                default:
                    break;
            }
        }

        if(display_override>=0)
            block=display_override;

        if(block){
            html_newline64();
            html_spacing64(top);
            html_indent64(left,current_fg,current_bg);
        }

        if(node->type==LXB_DOM_NODE_TYPE_TEXT){

            size_t length=0;

            lxb_char_t *text=
                lxb_dom_node_text_content(node,&length);

            if(text)html_text64(text,length,current,current_link,
                   current_fg,current_bg);
        }

        if(node->first_child)
            html_walk64(node->first_child,current,depth+1,
                   current_link,current_fg,current_bg);

        if(block){
            html_newline64();
            html_spacing64(bottom);
        }
    }
}

extern int js_dom_demo64(void *,int (*)(void *,const char *,const char *));
static int browser_dom_set64(void *opaque,const char *id,const char *text){
    lxb_dom_node_t *root=opaque;
    /* Iterative bounded traversal; avoid recursion on document depth. */
    lxb_dom_node_t *n=root;
    for(unsigned int count=0;n && count<65536;count++){
        if(n->type==LXB_DOM_NODE_TYPE_ELEMENT){
            size_t len=0;
            const lxb_char_t *v=lxb_dom_element_get_attribute(
                (lxb_dom_element_t *)n,(const lxb_char_t *)"id",2,&len);
            if(v && len==strlen(id) && !memcmp(v,id,len))
                return lxb_dom_node_text_content_set(n,(const lxb_char_t *)text,strlen(text))==LXB_STATUS_OK;
        }
        if(n->first_child){n=n->first_child;continue;}
        while(n!=root && !n->next)n=n->parent;
        if(n==root)break;
        n=n->next;
    }
    return 0;
}
static int browser_demo_result64;

static void browser_render_html64(
    unsigned char *data,unsigned int size,int trusted_demo){

    unsigned int body=0;

    for(unsigned int i=0;i+3<size;i++){
        if(data[i]==13&&data[i+1]==10&&
           data[i+2]==13&&data[i+3]==10){
            body=i+4;
            break;
        }
    }

    html_out64=0;
    form_ready64=0;
    form_focus64=0;
    form_name64[0]=0;
    form_value64[0]=0;
    form_action64[0]=0;
    browser_links64=0;

    unsigned int j=0;
    while(address64[j] && j<255){
        browser_base64[j]=address64[j];
        j++;
    }
    browser_base64[j]=0;

    browser_page64[0]=0;

    lxb_html_document_t *doc=lxb_html_document_create();

    if(!doc){
        print("[FAIL] Lexbor allocation\n");
        return;
    }

    lxb_html_document_scripting_set(doc,0);

    if(lxb_html_document_css_init(doc,1)!=LXB_STATUS_OK){
        lxb_html_document_destroy(doc);
        print("[FAIL] CSS initialisation\n");
        return;
    }

    lxb_html_document_style_mutation_init(doc);



    if(lxb_html_document_parse(
        doc,data+body,size-body)!=LXB_STATUS_OK){

        lxb_html_document_destroy(doc);
        print("[FAIL] Lexbor HTML parsing\n");
        return;
    }

    lxb_dom_node_t *root=(lxb_dom_node_t *)
        lxb_html_document_body_element(doc);

    if(trusted_demo)browser_demo_result64=root && js_dom_demo64(root,browser_dom_set64);

    if(root)
        html_walk64(root,0,0,0,
                   0xffffffffu,0xffffffffu);

    browser_page64[html_out64]=0;

    lxb_html_document_destroy(doc);

    print("[OK] Lexbor DOM rendered\n");
}
