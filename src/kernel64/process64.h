#ifndef AEVUM_PROCESS64_H
#define AEVUM_PROCESS64_H

int process_spawn64(int (*entry)(void *),void *arg);
int process_step64(void);
int process_pid64(void);
int process_reap64(int pid,int *status);
void process_yield64(void);

#endif
