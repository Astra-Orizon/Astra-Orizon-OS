#ifndef AEV_WCTYPE_H
#define AEV_WCTYPE_H
#include <wchar.h>
wint_t towlower(wint_t);wint_t towupper(wint_t);
int iswprint(wint_t);int iswalnum(wint_t);int iswalpha(wint_t);
int iswspace(wint_t);int iswupper(wint_t);int iswlower(wint_t);
#endif
