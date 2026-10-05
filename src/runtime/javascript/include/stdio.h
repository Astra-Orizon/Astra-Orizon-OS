#include <stddef.h>
#include <stdarg.h>
typedef struct AstraFile FILE;
extern FILE *stderr,*stdout;
int snprintf(char *,size_t,const char *,...);
int vsnprintf(char *,size_t,const char *,va_list);
int sprintf(char *,const char *,...);
int printf(const char *,...);
int fprintf(FILE *,const char *,...);
int fputc(int,FILE *);
int putchar(int);
int puts(const char *);
size_t fwrite(const void *,size_t,size_t,FILE *);
