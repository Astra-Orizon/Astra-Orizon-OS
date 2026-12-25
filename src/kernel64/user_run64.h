#ifndef AEVUM_USER_RUN64_H
#define AEVUM_USER_RUN64_H
#include "elf_image64.h"
typedef struct {
    int status;
    unsigned fault;
    uint64_t fault_address;
    uint64_t fault_error;
    unsigned syscalls;
} user_result64;
/* Single CPU, polling mode, opt-in initialization only. */
int user_init64(void);
int user_run64(const elf64_image *,user_result64 *,void (*)(const char *));
void user_set_exec_loader64(int (*)(const char *,elf64_image *));
void user_set_input64(int (*)(void));
void user_set_poll64(void (*)(void),void (*)(void));
#endif
