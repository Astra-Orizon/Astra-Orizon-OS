#ifndef AEVUM_STAGE4_H
#define AEVUM_STAGE4_H
#include <stdint.h>
enum { AEV_F_DUPFD=1,AEV_F_GETFD,AEV_F_SETFD,AEV_F_GETFL,AEV_F_SETFL,AEV_F_DUPFD_CLOEXEC };
enum { AEV_FD_CLOEXEC=1,AEV_O_NONBLOCK=0x800,AEV_O_CLOEXEC=0x1000 };
typedef struct {uint64_t next,inode;uint32_t type;char name[13];} aev_dir_wire;
typedef struct {int64_t sec,nsec;} aev_clock_wire;
typedef struct {int64_t user,system,child_user,child_system;} aev_times_wire;
#endif
