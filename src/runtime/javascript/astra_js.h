#ifndef ASTRA_JS_H
#define ASTRA_JS_H
typedef struct {
    void (*message)(const char *);
    int (*find)(const char *);
    const char *(*text)(int);
    void (*set_text)(int,const char *);
    void (*style)(int,const char *,const char *);
    void (*navigate)(const char *);
} astra_js_host;
int astra_js_reset(const astra_js_host *);
void astra_js_destroy(void);
int astra_js_eval(const char *,int);
const char *astra_js_error(void);
#endif
