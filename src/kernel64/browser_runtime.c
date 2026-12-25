#include <stddef.h>
#include <stdint.h>

#define HEAP_SIZE (64UL * 1024 * 1024)
#define ALIGNMENT 16UL

typedef struct block {
    size_t size;
    struct block *next;
    unsigned long available;
    unsigned long reserved;
} block;

static unsigned char heap[HEAP_SIZE]
    __attribute__((aligned(4096)));

static block *first;

extern void *memcpy(void *, const void *, size_t);
extern void *memset(void *, int, size_t);

static void heap_init(void){
    if(first)return;
    first=(block *)heap;
    first->size=HEAP_SIZE-sizeof(block);
    first->next=0;
    first->available=1;
}

void *malloc(size_t n){
    if(!n)n=1;
    if(n>HEAP_SIZE-ALIGNMENT)return 0;

    n=(n+ALIGNMENT-1)&~(ALIGNMENT-1);
    heap_init();

    for(block *b=first;b;b=b->next){
        if(!b->available || b->size<n)continue;

        if(b->size-n>=sizeof(block)+ALIGNMENT){
            block *tail=(block *)
                ((unsigned char *)(b+1)+n);

            tail->size=b->size-n-sizeof(block);
            tail->available=1;
            tail->next=b->next;

            b->next=tail;
            b->size=n;
        }

        b->available=0;
        return b+1;
    }

    return 0;
}

void free(void *p){
    if(!p)return;

    block *b=((block *)p)-1;
    b->available=1;

    for(block *c=first;c && c->next;){
        if(c->available && c->next->available){
            c->size+=sizeof(block)+c->next->size;
            c->next=c->next->next;
        }else{
            c=c->next;
        }
    }
}

void *calloc(size_t count,size_t size){
    if(size && count>SIZE_MAX/size)return 0;

    size_t total=count*size;
    void *p=malloc(total);

    if(p)memset(p,0,total);
    return p;
}

void *realloc(void *p,size_t n){
    if(!p)return malloc(n);

    if(!n){
        free(p);
        return 0;
    }

    block *b=((block *)p)-1;

    if(b->size>=n)return p;

    void *q=malloc(n);
    if(!q)return 0;

    memcpy(q,p,b->size);
    free(p);

    return q;
}

void *memchr(const void *p,int c,size_t n){
    const unsigned char *s=p;
    while(n--){
        if(*s==(unsigned char)c)return (void *)s;
        s++;
    }
    return 0;
}

int strncmp(const char *a,const char *b,size_t n){
    while(n--){
        unsigned char x=*a++;
        unsigned char y=*b++;
        if(x!=y)return (int)x-(int)y;
        if(!x)return 0;
    }
    return 0;
}

/* Native QuickJS runtime support */

size_t malloc_usable_size(void *p){
    if(!p)return 0;
    return (((block *)p)-1)->size;
}

int abs(int n){
    return n<0?-n:n;
}

char *strchr(const char *s,int c){
    unsigned char target=(unsigned char)c;

    for(;;s++){
        if((unsigned char)*s==target)
            return (char *)s;

        if(!*s)return 0;
    }
}

char *strrchr(const char *s,int c){
    const char *last=0;
    unsigned char target=(unsigned char)c;

    for(;;s++){
        if((unsigned char)*s==target)
            last=s;

        if(!*s)return (char *)last;
    }
}

