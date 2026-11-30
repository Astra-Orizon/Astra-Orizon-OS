#ifndef ASTRA_PROCESS_H
#define ASTRA_PROCESS_H
#include "../browser/astra_exec.h"
#define ASTRA_PROCESS_MAX 8
#define ASTRA_PROCESS_MEMORY (8u*1024u*1024u)
enum { ASTRA_ROLE_BROWSER=1, ASTRA_ROLE_RENDERER=2, ASTRA_ROLE_GPU=3, ASTRA_ROLE_NETWORK=4 };
typedef struct { unsigned int pid,entry,image_start,image_end,stack,state; } astra_process_t;
void astra_process_init(void);
int astra_process_spawn(const unsigned char *image,unsigned int length,astra_process_t *out);
int astra_process_spawn_role(const unsigned char *image,unsigned int length,unsigned int role,const char *site,astra_process_t *out);
void astra_process_tick(void);
#endif
