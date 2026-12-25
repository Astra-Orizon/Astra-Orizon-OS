#include <stddef.h>
#include <stdint.h>
#include <locale.h>
#include <string.h>
#include <math.h>
#include "dtoa.h"

char *strcpy(char *dst,const char *src)
{
    char *result=dst;
    while((*dst++=*src++));
    return result;
}

size_t strspn(const char *s,const char *accept)
{
    size_t n=0;
    while(s[n] && strchr(accept,s[n]))
        n++;
    return n;
}

char *strpbrk(const char *s,const char *accept)
{
    while(*s){
        if(strchr(accept,*s))
            return (char *)s;
        s++;
    }
    return 0;
}

char *strstr(const char *s,const char *needle)
{
    size_t n=strlen(needle);

    if(!n)return (char *)s;

    while(*s){
        if(!strncmp(s,needle,n))
            return (char *)s;
        s++;
    }

    return 0;
}

int strcoll(const char *a,const char *b)
{
    return strcmp(a,b);
}

struct lconv *localeconv(void)
{
    static struct lconv locale={
        .decimal_point=".",
        .thousands_sep="",
        .grouping="",
        .int_curr_symbol="",
        .currency_symbol="",
        .mon_decimal_point="",
        .mon_thousands_sep="",
        .mon_grouping="",
        .positive_sign="",
        .negative_sign="",
        .int_frac_digits=127,
        .frac_digits=127,
        .p_cs_precedes=127,
        .p_sep_by_space=127,
        .n_cs_precedes=127,
        .n_sep_by_space=127,
        .p_sign_posn=127,
        .n_sign_posn=127
    };

    return &locale;
}

double frexp(double value,int *exponent)
{
    union {
        double d;
        uint64_t u;
    } v={.d=value};

    unsigned e=(v.u>>52)&2047;

    *exponent=0;

    if(e==2047 || value==0.0)
        return value;

    if(e==0){
        double result=frexp(
            value*18014398509481984.0,
            exponent
        );

        *exponent-=54;
        return result;
    }

    *exponent=(int)e-1022;

    v.u=(v.u & 0x800fffffffffffffULL)
        | (1022ULL<<52);

    return v.d;
}

double strtod(const char *s,char **end)
{
    const char *original=s;
    const char *next;
    JSATODTempMem temp;

    while(*s==' ' || *s=='\t' ||
          *s=='\n' || *s=='\r' ||
          *s=='\v' || *s=='\f')
        s++;

    double result=js_atod(s,&next,0,0,&temp);

    if(next==s){
        if(end)*end=(char *)original;
        return 0.0;
    }

    if(end)*end=(char *)next;

    return result;
}
