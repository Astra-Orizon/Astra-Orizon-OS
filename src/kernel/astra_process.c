#include "astra_process.h"
static astra_process_t table[ASTRA_PROCESS_MAX];
static unsigned int role_table[ASTRA_PROCESS_MAX];
static char site_table[ASTRA_PROCESS_MAX][64];
static unsigned char memory[ASTRA_PROCESS_MEMORY];
void astra_process_init(void){for(unsigned int i=0;i<ASTRA_PROCESS_MAX;i++){table[i].pid=0;table[i].state=0;role_table[i]=0;site_table[i][0]=0;}}
int astra_process_spawn(const unsigned char *image,unsigned int length,astra_process_t *out){
    return astra_process_spawn_role(image,length,ASTRA_ROLE_BROWSER,"astra://browser",out);
}
int astra_process_spawn_role(const unsigned char *image,unsigned int length,unsigned int role,const char *site,astra_process_t *out){
    astra_exec_header_t h;if(!astra_exec_validate(image,length,&h)||!out)return -1;
    unsigned int total=h.code_size+h.data_size;if(total>ASTRA_PROCESS_MEMORY)return -1;
    for(unsigned int i=0;i<ASTRA_PROCESS_MAX;i++)if(!table[i].pid){
        for(unsigned int j=0;j<h.code_size;j++)memory[j]=image[32+j];
        for(unsigned int j=h.code_size;j<total;j++)memory[j]=0;
        table[i].pid=i+1;table[i].entry=h.entry_offset;table[i].image_start=0;table[i].image_end=total;role_table[i]=role;int n=0;while(site&&site[n]&&n<63){site_table[i][n]=site[n];n++;}site_table[i][n]=0;
        table[i].stack=ASTRA_PROCESS_MEMORY-4096;table[i].state=1;*out=table[i];return (int)table[i].pid;
    }
    return -1;
}
void astra_process_tick(void){
    for(unsigned int i=0;i<ASTRA_PROCESS_MAX;i++)if(table[i].pid&&table[i].state==1) table[i].state=1;
}
