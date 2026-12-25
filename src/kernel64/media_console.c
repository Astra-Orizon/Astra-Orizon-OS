#include <stddef.h>
#include <stdarg.h>

extern int vsnprintf(
    char *, size_t, const char *, va_list);

extern void js_console64(const char *);

int printf(const char *format, ...)
{
    char buffer[2048];

    va_list args;
    va_start(args, format);

    int result = vsnprintf(
        buffer, sizeof(buffer), format, args);

    va_end(args);

    if(result < 0)
        return result;

    buffer[sizeof(buffer)-1] = 0;
    js_console64(buffer);

    return result;
}
