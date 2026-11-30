#include "astra_js.h"
#include <inttypes.h>
#include "quickjs.h"
#include <string.h>
#include "browser-api.h"
static JSRuntime *runtime;
static JSContext *context;
static astra_js_host host;
static unsigned int budget;
static char error[256];
static unsigned int now_ms;
static JSValue element_op(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){
    (void)self;int op,row;if(argc<3||JS_ToInt32(c,&op,argv[0])||JS_ToInt32(c,&row,argv[1]))return JS_EXCEPTION;
    const char*value=JS_ToCString(c,argv[2]);if(!value)return JS_EXCEPTION;
    int result=host.element?host.element(op,row,value):-1;JS_FreeCString(c,value);
    if(result<0)return JS_ThrowRangeError(c,"DOM capacity exceeded or invalid node");return JS_NewInt32(c,result);
}
static char *module_name(JSContext*c,const char*base,const char*name,void*opaque){
    (void)opaque;char url[512];
    if(name[0]!='/'&&strncmp(name,"./",2)&&strncmp(name,"../",3)&&strncmp(name,"http://",7)&&strncmp(name,"https://",8)){JS_ThrowTypeError(c,"Bare module specifiers require an import map");return 0;}
    if(!host.resolve||!host.resolve(base,name,url,sizeof(url))){JS_ThrowTypeError(c,"Cannot resolve module '%s'",name);return 0;}
    return js_strdup(c,url);
}
static JSModuleDef *module_load(JSContext*c,const char*name,void*opaque){
    (void)opaque;int status=0;const char*source=host.resource?host.resource(name,&status):0;
    if(!source||status<200||status>=300){JS_ThrowReferenceError(c,"Module request failed: %s",name);return 0;}
    char*copy=js_strdup(c,source);if(!copy)return 0;
    JSValue v=JS_Eval(c,copy,strlen(copy),name,JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);js_free(c,copy);
    if(JS_IsException(v))return 0;
    JSModuleDef*m=JS_VALUE_GET_PTR(v);JSValue meta=JS_GetImportMeta(c,m);JS_SetPropertyStr(c,meta,"url",JS_NewString(c,name));JS_FreeValue(c,meta);JS_FreeValue(c,v);return m;
}
static JSValue request(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){
    (void)self;if(!argc)return JS_ThrowTypeError(c,"URL required");const char*name=JS_ToCString(c,argv[0]);if(!name)return JS_EXCEPTION;
    char url[512];int ok=host.resolve&&host.resolve(host.page_url?host.page_url:"",name,url,sizeof(url));JS_FreeCString(c,name);
    if(!ok)return JS_ThrowTypeError(c,"Invalid fetch URL");
    int status=0;const char*source=host.resource?host.resource(url,&status):0;
    if(!source)return JS_ThrowTypeError(c,"Network request failed");
    JSValue response=JS_NewObject(c);JS_SetPropertyStr(c,response,"status",JS_NewInt32(c,status));JS_SetPropertyStr(c,response,"url",JS_NewString(c,url));JS_SetPropertyStr(c,response,"text",JS_NewString(c,source));return response;
}
static JSValue clock_now(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;(void)argc;(void)argv;return JS_NewFloat64(c,now_ms);}
static int interrupt(JSRuntime *rt,void *opaque){(void)rt;(void)opaque;if(!budget)return 1;budget--;return 0;}
static void save_error(void){JSValue e=JS_GetException(context);const char*s=JS_ToCString(context,e);if(s){size_t n=strlen(s);if(n>255)n=255;memcpy(error,s,n);error[n]=0;JS_FreeCString(context,s);}else strcpy(error,"JavaScript exception");JS_FreeValue(context,e);}
static JSValue message(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;for(int i=0;i<argc;i++){const char*s=JS_ToCString(c,argv[i]);if(!s)return JS_EXCEPTION;if(host.message)host.message(s);JS_FreeCString(c,s);}return JS_UNDEFINED;}
static JSValue find(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;if(!argc)return JS_NewInt32(c,-1);const char*s=JS_ToCString(c,argv[0]);if(!s)return JS_EXCEPTION;int row=host.find?host.find(s):-1;JS_FreeCString(c,s);return JS_NewInt32(c,row);}
static JSValue text(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;int row=-1;if(!argc||JS_ToInt32(c,&row,argv[0]))return JS_EXCEPTION;if(argc==1){const char*s=host.text?host.text(row):"";return JS_NewString(c,s?s:"");}const char*s=JS_ToCString(c,argv[1]);if(!s)return JS_EXCEPTION;if(host.set_text)host.set_text(row,s);JS_FreeCString(c,s);return JS_UNDEFINED;}
static JSValue style(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;int row;if(argc<3)return JS_UNDEFINED;if(JS_ToInt32(c,&row,argv[0]))return JS_EXCEPTION;const char*k=JS_ToCString(c,argv[1]);if(!k)return JS_EXCEPTION;const char*v=JS_ToCString(c,argv[2]);if(!v){JS_FreeCString(c,k);return JS_EXCEPTION;}if(host.style)host.style(row,k,v);JS_FreeCString(c,k);JS_FreeCString(c,v);return JS_UNDEFINED;}
static JSValue navigate(JSContext*c,JSValueConst self,int argc,JSValueConst*argv){(void)self;if(argc){const char*s=JS_ToCString(c,argv[0]);if(!s)return JS_EXCEPTION;if(host.navigate)host.navigate(s);JS_FreeCString(c,s);}return JS_UNDEFINED;}
void astra_js_destroy(void){if(context)JS_FreeContext(context);if(runtime)JS_FreeRuntime(runtime);context=0;runtime=0;}
int astra_js_reset(const astra_js_host*h){astra_js_destroy();host=*h;error[0]=0;now_ms=0;budget=10000;runtime=JS_NewRuntime();if(!runtime)return-1;JS_SetMemoryLimit(runtime,4u*1024u*1024u);JS_SetMaxStackSize(runtime,24u*1024u);JS_SetInterruptHandler(runtime,interrupt,0);JS_SetModuleLoaderFunc(runtime,module_name,module_load,0);context=JS_NewContext(runtime);if(!context){astra_js_destroy();return-1;}JSValue g=JS_GetGlobalObject(context);
    JS_SetPropertyStr(context,g,"__astraRequest",JS_NewCFunction(context,request,"request",1));
    JS_SetPropertyStr(context,g,"__astraNow",JS_NewCFunction(context,clock_now,"now",0));
    JS_SetPropertyStr(context,g,"__astraNode",JS_NewCFunction(context,element_op,"node",3));
    JS_SetPropertyStr(context,g,"__astraMessage",JS_NewCFunction(context,message,"message",1));
    JS_SetPropertyStr(context,g,"__astraFind",JS_NewCFunction(context,find,"find",1));
    JS_SetPropertyStr(context,g,"__astraText",JS_NewCFunction(context,text,"text",2));
    JS_SetPropertyStr(context,g,"__astraStyle",JS_NewCFunction(context,style,"style",3));
    JS_SetPropertyStr(context,g,"__astraNavigate",JS_NewCFunction(context,navigate,"navigate",1));JS_FreeValue(context,g);
    int initialized=astra_js_eval(
      "globalThis.window=globalThis;globalThis.self=globalThis;"
      "globalThis.console={log:__astraMessage,warn:__astraMessage,error:__astraMessage};globalThis.alert=__astraMessage;"
      "globalThis.__astraElements=new Map();"
      "globalThis.__astraElement=i=>{if(i<0)return null;if(__astraElements.has(i))return __astraElements.get(i);"
      "const e={get textContent(){return __astraText(i)},set textContent(v){__astraText(i,String(v))},"
      "get innerText(){return this.textContent},set innerText(v){this.textContent=v},"
      "style:new Proxy({}, {set(o,k,v){__astraStyle(i,k,String(v));o[k]=v;return true}})};"
      "__astraElements.set(i,e);return e};"
      "globalThis.document={getElementById(id){return __astraElement(__astraFind(String(id)))}};"
      "globalThis.location={assign:__astraNavigate,set href(v){__astraNavigate(String(v))}};",-1);
    return initialized?initialized:astra_js_eval(astra_browser_api,-1);
}
int astra_js_eval(const char*source,int self){if(!context){strcpy(error,"JavaScript runtime unavailable");return-1;}error[0]=0;budget=10000;JS_UpdateStackTop(runtime);JSValue result;
    if(self<0)result=JS_Eval(context,source,strlen(source),host.page_url?host.page_url:"page.js",JS_EVAL_TYPE_GLOBAL);
    else {JSValue g=JS_GetGlobalObject(context);JSValue fn=JS_GetPropertyStr(context,g,"Function");JSValue body=JS_NewString(context,source);JSValue callable=JS_CallConstructor(context,fn,1,&body);JS_FreeValue(context,fn);JS_FreeValue(context,body);JSValue element_fn=JS_GetPropertyStr(context,g,"__astraElement");JSValue row=JS_NewInt32(context,self);JSValue element=JS_Call(context,element_fn,JS_UNDEFINED,1,&row);JS_FreeValue(context,element_fn);JS_FreeValue(context,g);if(JS_IsException(callable)||JS_IsException(element)){JS_FreeValue(context,callable);JS_FreeValue(context,element);save_error();return-1;}result=JS_Call(context,callable,element,0,0);JS_FreeValue(context,element);JS_FreeValue(context,callable);}
    if(JS_IsException(result)){save_error();return-1;}JS_FreeValue(context,result);JSContext*job;int n=0,r;while(n++<1024&&(r=JS_ExecutePendingJob(runtime,&job))>0){}if(n>=1024){strcpy(error,"JavaScript job limit reached");return-1;}if(r<0){save_error();return-1;}return 0;
}
const char *astra_js_error(void){return error;}

int astra_js_module(const char*source,const char*name){
    if(!context)return-1;error[0]=0;budget=10000;JS_UpdateStackTop(runtime);
    JSValue compiled=JS_Eval(context,source,strlen(source),name,JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    if(JS_IsException(compiled)){save_error();return-1;}
    JSValue meta=JS_GetImportMeta(context,JS_VALUE_GET_PTR(compiled));JS_SetPropertyStr(context,meta,"url",JS_NewString(context,name));JS_FreeValue(context,meta);
    JSValue result=JS_EvalFunction(context,compiled);if(JS_IsException(result)){save_error();return-1;}
    JSContext*job;int count=0,r=0;while(count++<1024&&(r=JS_ExecutePendingJob(runtime,&job))>0){}
    if(r<0){save_error();JS_FreeValue(context,result);return-1;}
    if(JS_PromiseState(context,result)==JS_PROMISE_REJECTED){JSValue reason=JS_PromiseResult(context,result);JS_Throw(context,reason);save_error();JS_FreeValue(context,result);return-1;}
    JS_FreeValue(context,result);if(count>=1024){strcpy(error,"JavaScript job limit reached");return-1;}return 0;
}
int astra_js_tick(unsigned int milliseconds){if(!context)return 0;now_ms=milliseconds;return astra_js_eval("globalThis.__astraTick && __astraTick()",-1);}
int astra_js_dispatch(int row,const char*type){
    if(!context)return 0;JSValue global=JS_GetGlobalObject(context);JSValue fn=JS_GetPropertyStr(context,global,"__astraDispatch");JSValue args[]={JS_NewInt32(context,row),JS_NewString(context,type)};
    budget=10000;JS_UpdateStackTop(runtime);JSValue result=JS_Call(context,fn,JS_UNDEFINED,2,args);JS_FreeValue(context,args[1]);JS_FreeValue(context,fn);JS_FreeValue(context,global);
    if(JS_IsException(result)){save_error();return-1;}int canceled=JS_IsBool(result)&&!JS_ToBool(context,result);JS_FreeValue(context,result);if(astra_js_eval("void 0",-1))return-1;return canceled;
}
