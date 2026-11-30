#include <stdio.h>
#include <stdlib.h>
#include "astra_css.h"
#include "css_cases.h"
static void report(const char *name,int ok) { printf("%s CSS: %s\n",ok?"PASS":"FAIL",name); }
int main(void) {
    int failed=astra_css_cases(report);
    static astra_css_sheet sheet;
    unsigned int seed=1234567;
    const char alphabet[]="p.#a,b{}:;!/*'\\\"()0123456789% -\n";
    for(int trial=0;trial<20000;trial++) {
        int len=trial%1024;
        /* Exact allocation: sanitizer catches a read even one byte past len. */
        char *input=malloc((unsigned int)len+1);
        if(!input) return 2;
        for(int i=0;i<len;i++) {
            seed=seed*1664525u+1013904223u;
            input[i]=alphabet[(seed>>16)%(sizeof(alphabet)-1)];
        }
        input[len]=0;
        astra_css_reset(&sheet);astra_css_parse(&sheet,input,len);
        astra_css_style st={0};astra_css_apply(&sheet,"p","a","a b",&st);
        astra_css_inline(input,&st);
        free(input);
    }
    puts("PASS CSS: 20000 deterministic malformed-input sanitizer trials");
    return failed?1:0;
}
