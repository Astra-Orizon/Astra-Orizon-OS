#include <stdint.h>
#include <ctype.h>

static unsigned short classes[384];
static int32_t lower[384];
static int32_t upper[384];

static const unsigned short *class_ptr=classes+128;
static const int32_t *lower_ptr=lower+128;
static const int32_t *upper_ptr=upper+128;

static int initialized;

static void ctype_init64(void)
{
    if(initialized)return;

    for(int c=-128;c<256;c++){
        int i=c+128;
        unsigned short flags=0;

        int up=c>='A' && c<='Z';
        int lo=c>='a' && c<='z';
        int digit=c>='0' && c<='9';
        int alpha=up || lo;
        int printable=c>=32 && c<=126;
        int graph=c>=33 && c<=126;
        int space=c==' ' || (c>=9 && c<=13);

        if(up)flags|=_ISupper;
        if(lo)flags|=_ISlower;
        if(alpha)flags|=_ISalpha;
        if(digit)flags|=_ISdigit;

        if(digit ||
           (c>='A' && c<='F') ||
           (c>='a' && c<='f'))
            flags|=_ISxdigit;

        if(space)flags|=_ISspace;
        if(printable)flags|=_ISprint;
        if(graph)flags|=_ISgraph;

        if(c==' ' || c=='\t')
            flags|=_ISblank;

        if((c>=0 && c<32) || c==127)
            flags|=_IScntrl;

        if(graph && !alpha && !digit)
            flags|=_ISpunct;

        if(alpha || digit)
            flags|=_ISalnum;

        classes[i]=flags;
        lower[i]=up ? c+32 : c;
        upper[i]=lo ? c-32 : c;
    }

    initialized=1;
}

const unsigned short int **__ctype_b_loc(void)
{
    ctype_init64();
    return &class_ptr;
}

const int32_t **__ctype_tolower_loc(void)
{
    ctype_init64();
    return &lower_ptr;
}

const int32_t **__ctype_toupper_loc(void)
{
    ctype_init64();
    return &upper_ptr;
}

static int native_errno;

int *__errno_location(void)
{
    return &native_errno;
}
