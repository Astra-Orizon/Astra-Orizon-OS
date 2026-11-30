#ifndef ASTRA_JS_MALLOC_H
#define ASTRA_JS_MALLOC_H

/* QuickJS requests this header for the i686 Linux compiler target.
 * Allocation itself is supplied by Astra's freestanding runtime. */
#include <stddef.h>
size_t malloc_usable_size(void *ptr);

#endif
