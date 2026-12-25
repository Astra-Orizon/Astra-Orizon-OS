#ifndef AEVUM_TIME_H
#define AEVUM_TIME_H
#include <sys/types.h>
struct timespec {time_t tv_sec;long tv_nsec;};
struct tm {int tm_sec,tm_min,tm_hour,tm_mday,tm_mon,tm_year,tm_wday,tm_yday,tm_isdst;};
typedef int clockid_t;
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define CLOCKS_PER_SEC 100L
int clock_gettime(clockid_t,struct timespec *);
int nanosleep(const struct timespec *,struct timespec *);
time_t time(time_t *);clock_t clock(void);
double difftime(time_t,time_t);
struct tm *gmtime(const time_t *);struct tm *localtime(const time_t *);
struct tm *gmtime_r(const time_t *,struct tm *);
struct tm *localtime_r(const time_t *,struct tm *);
time_t mktime(struct tm *);
size_t strftime(char *,size_t,const char *,const struct tm *);
#endif
