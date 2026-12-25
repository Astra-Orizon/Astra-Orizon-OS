#include "astra_exec.h"

static unsigned int le32(const unsigned char *p){return (unsigned int)p[0]|((unsigned int)p[1]<<8)|((unsigned int)p[2]<<16)|((unsigned int)p[3]<<24);}
int astra_exec_validate(const unsigned char *image, unsigned int length,
                        astra_exec_header_t *header){
    if(!image||!header||length<32)return 0;
    header->magic=le32(image);header->version=le32(image+4);header->entry_offset=le32(image+8);
    header->code_size=le32(image+12);header->data_size=le32(image+16);header->flags=le32(image+20);
    header->required_memory=le32(image+24);header->checksum=le32(image+28);
    if(header->magic!=ASTRA_EXEC_MAGIC||header->version!=ASTRA_EXEC_VERSION||!(header->flags&ASTRA_EXEC_FLAG_USER))return 0;
    if(header->entry_offset>=header->code_size||header->code_size>length-32||header->data_size>0x10000000u)return 0;
    if(header->required_memory<header->code_size+header->data_size)return 0;
    return 1;
}
