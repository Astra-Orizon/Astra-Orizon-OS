#ifndef ASTRA_LOCALE_H
#define ASTRA_LOCALE_H

struct lconv {
    char *decimal_point;
};

struct lconv *localeconv(void);

#endif
