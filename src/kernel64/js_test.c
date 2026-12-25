#include "quickjs.h"

extern void js_console64(const char *);
extern unsigned int js_milliseconds64(void);

static int js_interrupt(JSRuntime *rt,void *opaque){
    (void)rt;
    unsigned int start=*(unsigned int *)opaque;
    return js_milliseconds64()-start>2000;
}

void js_test64(void){
    JSRuntime *rt=JS_NewRuntime();

    if(!rt){
        js_console64("[FAIL] QuickJS runtime allocation\n");
        return;
    }

    JS_SetMemoryLimit(rt,16*1024*1024);
    JS_SetMaxStackSize(rt,32*1024);

    unsigned int start=js_milliseconds64();
    JS_SetInterruptHandler(rt,js_interrupt,&start);

    JSContext *ctx=JS_NewContext(rt);

    if(!ctx){
        js_console64("[FAIL] QuickJS context allocation\n");
        JS_FreeRuntime(rt);
        return;
    }

    const char script[]=
        "JSON.stringify({"
        "os:'AevumOS',"
        "engine:'QuickJS',"
        "result:Math.sqrt(144),"
        "javascript:true"
        "})";

    JSValue result=JS_Eval(ctx,script,sizeof(script)-1,
        "native-test.js",JS_EVAL_TYPE_GLOBAL);

    if(JS_IsException(result)){
        js_console64("[FAIL] JavaScript execution\n");
        JSValue error=JS_GetException(ctx);
        const char *message=JS_ToCString(ctx,error);

        if(message){
            js_console64(message);
            js_console64("\n");
            JS_FreeCString(ctx,message);
        }

        JS_FreeValue(ctx,error);
    }else{
        const char *text=JS_ToCString(ctx,result);

        if(text){
            js_console64("[OK] Native JavaScript: ");
            js_console64(text);
            js_console64("\n");
            JS_FreeCString(ctx,text);
        }
    }

    JS_FreeValue(ctx,result);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

/* Trusted local browser scripts only; no network script execution. */
typedef int (*dom_set64)(void *,const char *,const char *);
struct dom_bridge64 { void *doc; dom_set64 set; };
static JSValue dom_set_text64(JSContext *ctx, JSValueConst self,
                              int argc, JSValueConst *argv){
    (void)self;
    struct dom_bridge64 *b=JS_GetContextOpaque(ctx);
    if(argc!=2 || !b)return JS_FALSE;
    const char *id=JS_ToCString(ctx,argv[0]);
    if(!id)return JS_EXCEPTION;
    const char *text=JS_ToCString(ctx,argv[1]);
    if(!text){JS_FreeCString(ctx,id);return JS_EXCEPTION;}
    int ok=b->set(b->doc,id,text);
    JS_FreeCString(ctx,text);JS_FreeCString(ctx,id);
    return JS_NewBool(ctx,ok);
}
int js_dom_demo64(void *doc,dom_set64 set){
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 0;
    JS_SetMemoryLimit(rt,16*1024*1024);
    JS_SetMaxStackSize(rt,32*1024);
    unsigned int start=js_milliseconds64();
    JS_SetInterruptHandler(rt,js_interrupt,&start);
    JSContext *ctx=JS_NewContext(rt);
    if(!ctx){JS_FreeRuntime(rt);return 0;}
    struct dom_bridge64 bridge={doc,set};
    JS_SetContextOpaque(ctx,&bridge);
    JSValue global=JS_GetGlobalObject(ctx);
    int installed=JS_SetPropertyStr(ctx,global,"__setText",JS_NewCFunction(ctx,dom_set_text64,"__setText",2));
    JS_FreeValue(ctx,global);
    const char script[]="const document={getElementById(id){return {set textContent(v){if(!__setText(id,String(v)))throw Error('DOM update failed');}};}}; document.getElementById('result').textContent='JavaScript changed this HTML: '+(6*7); true;";
    int ok=0;
    if(installed>=0){JSValue result=JS_Eval(ctx,script,sizeof(script)-1,"local-demo.js",JS_EVAL_TYPE_GLOBAL);ok=!JS_IsException(result);JS_FreeValue(ctx,result);}
    JS_FreeContext(ctx);JS_FreeRuntime(rt);return ok;
}
