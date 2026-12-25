#ifndef ASTRA_JS_H
#define ASTRA_JS_H
typedef struct {
    void (*message)(const char *);
    int (*find)(const char *);
    const char *(*text)(int);
    void (*set_text)(int,const char *);
    void (*style)(int,const char *,const char *);
    void (*navigate)(const char *);
    int (*resolve)(const char *base,const char *name,char *out,unsigned int size);
    const char *(*resource)(const char *url,int *status);
    const char *page_url;
    int (*element)(int operation,int row,const char *value);
} astra_js_host;
int astra_js_reset(const astra_js_host *);
void astra_js_destroy(void);
int astra_js_eval(const char *,int);
int astra_js_module(const char *,const char *);
int astra_js_tick(unsigned int milliseconds);
int astra_js_dispatch(int row,const char *type);
const char *astra_js_error(void);
#endif
