#ifndef AEV_WCHAR_H
#define AEV_WCHAR_H
#include <stddef.h>
typedef unsigned int wint_t;
typedef struct {unsigned state;} mbstate_t;
#define WEOF ((wint_t)-1)
size_t mbrtowc(wchar_t *,const char *,size_t,mbstate_t *);
size_t mbrlen(const char *,size_t,mbstate_t *);
size_t wcrtomb(char *,wchar_t,mbstate_t *);
int mbsinit(const mbstate_t *);
wint_t btowc(int);
int wctob(wint_t);
size_t wcslen(const wchar_t *);
#endif
