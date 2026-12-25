#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
/* Per-address-space, 2 MiB arena. Copied with fork, discarded by exec. */
#define ARENA (2u*1024u*1024u)
typedef struct block {size_t len;struct block *next;unsigned used;unsigned pad;} block;
#define HEADER ((sizeof(block)+15)&~(size_t)15)
static unsigned char heap[ARENA] __attribute__((aligned(16)));
static block *head;
void *malloc(size_t n)
{
    if(!n)n=1;
    if(n>ARENA-HEADER-15){errno=ENOMEM;return NULL;}
    n=(n+15)&~(size_t)15;
    if(!head){head=(void*)heap;head->len=ARENA-HEADER;head->next=NULL;head->used=0;}
    for(block*b=head;b;b=b->next){
        if(b->used||b->len<n)continue;
        if(b->len-n>=HEADER+16){block*q=(void*)((unsigned char*)b+HEADER+n);q->len=b->len-n-HEADER;q->next=b->next;q->used=0;b->next=q;b->len=n;}
        b->used=1;return (unsigned char*)b+HEADER;
    }
    errno=ENOMEM;return NULL;
}
static block *find(void*p){for(block*b=head;b;b=b->next)if((unsigned char*)b+HEADER==p&&b->used)return b;return NULL;}
void free(void*p)
{
    if(!p)return;
    block*b=find(p);if(!b)return;
    b->used=0;
    for(b=head;b&&b->next;){if(!b->used&&!b->next->used){b->len+=HEADER+b->next->len;b->next=b->next->next;}else b=b->next;}
}
void *calloc(size_t a,size_t b){if(b&&a>SIZE_MAX/b){errno=ENOMEM;return NULL;}size_t n=a*b;void*p=malloc(n);if(p)memset(p,0,n);return p;}
void *realloc(void*p,size_t n){if(!p)return malloc(n);if(!n){free(p);return NULL;}block*b=find(p);if(!b){errno=EINVAL;return NULL;}if(n<=b->len)return p;void*q=malloc(n);if(!q)return NULL;memcpy(q,p,b->len);free(p);return q;}
