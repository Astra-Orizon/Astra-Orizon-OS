#ifndef AEV_STDLIB_H
#define AEV_STDLIB_H
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void *malloc(size_t);
void *calloc(size_t,size_t);
void *realloc(void *,size_t);
void free(void *);
char *getenv(const char *);
int setenv(const char *,const char *,int);
int unsetenv(const char *);
long strtol(const char *,char **,int);
unsigned long strtoul(const char *,char **,int);
int atoi(const char *);
int atexit(void (*)(void));
void exit(int) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));
void qsort(void *,size_t,size_t,int (*)(const void *,const void *));
void *bsearch(const void *,const void *,size_t,size_t,int (*)(const void *,const void *));
long long strtoll(const char *,char **,int);
unsigned long long strtoull(const char *,char **,int);
long atol(const char *);
long long atoll(const char *);
int abs(int);
long labs(long);
long long llabs(long long);
#define MB_CUR_MAX ((size_t)1)
#define RAND_MAX 2147483647
int rand(void);void srand(unsigned);
char *mktemp(char *);int mkstemp(char *);
long random(void);void srandom(unsigned);
#endif
