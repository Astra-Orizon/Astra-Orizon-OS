#ifndef AEV_STDIO_H
#define AEV_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#define EOF (-1)
#define BUFSIZ 1024
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
typedef struct AEV_FILE FILE;
extern FILE *stdin,*stdout,*stderr;
FILE *fopen(const char *,const char *);
FILE *fdopen(int,const char *);
int fclose(FILE *);
int fflush(FILE *);
int fileno(FILE *);
int feof(FILE *);
int ferror(FILE *);
void clearerr(FILE *);
size_t fread(void *,size_t,size_t,FILE *);
size_t fwrite(const void *,size_t,size_t,FILE *);
int fgetc(FILE *);
int getc(FILE *);
int getchar(void);
int ungetc(int,FILE *);
char *fgets(char *,int,FILE *);
int fputc(int,FILE *);
int putc(int,FILE *);
int putchar(int);
int fputs(const char *,FILE *);
int puts(const char *);
int fseek(FILE *,long,int);
long ftell(FILE *);
int printf(const char *,...);
int fprintf(FILE *,const char *,...);
int snprintf(char *,size_t,const char *,...);
int vsnprintf(char *,size_t,const char *,va_list);
int vfprintf(FILE *,const char *,va_list);
int vprintf(const char *,va_list);
int sprintf(char *,const char *,...);
int vsprintf(char *,const char *,va_list);
void perror(const char *);
void rewind(FILE *);
void setlinebuf(FILE *);
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
int setvbuf(FILE *,char *,int,size_t);
int rename(const char *,const char *);
int remove(const char *);
#endif
