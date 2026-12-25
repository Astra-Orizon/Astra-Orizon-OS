#ifndef AEVUM_USER_SPACE64_H
#define AEVUM_USER_SPACE64_H
#include "elf_image64.h"
#include <stdint.h>
#include <stddef.h>
#define USER_TABLE_MAX64 128
typedef struct {
    uint64_t *root;
    void *allocation[USER_TABLE_MAX64];
    unsigned count;
} user_space64;
int user_space_build64(user_space64 *,const uint64_t *,const elf64_image *);
void user_space_drop64(user_space64 *);
void *user_translate64(const user_space64 *,uint64_t,int,int);
int user_range64(const user_space64 *,uint64_t,size_t,int);
int user_copy64(const user_space64 *,uint64_t,void *,size_t,int);
#endif
