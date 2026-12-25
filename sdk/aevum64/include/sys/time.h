#ifndef AEVUM_SYS_TIME_H
#define AEVUM_SYS_TIME_H
#include <time.h>
struct timeval {time_t tv_sec;long tv_usec;};
struct timezone {int tz_minuteswest,tz_dsttime;};
int gettimeofday(struct timeval *,void *);
#endif
