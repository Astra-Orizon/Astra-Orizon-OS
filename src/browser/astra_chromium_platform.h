#ifndef ASTRA_CHROMIUM_PLATFORM_H
#define ASTRA_CHROMIUM_PLATFORM_H

#include "../kernel/astra_process.h"

typedef struct { unsigned int address,width,height,stride; } astra_chromium_surface_t;

typedef struct {
    void *(*allocate)(unsigned int bytes, unsigned int writable);
    unsigned int (*milliseconds)(void);
    int (*spawn)(const unsigned char *image, unsigned int length,
                 unsigned int role, const char *site, astra_process_t *out);
    int (*send)(unsigned int source, unsigned int target, const void *data, unsigned int length);
    int (*receive)(unsigned int target, void *data, unsigned int capacity, unsigned int *source);
    int (*create_surface)(unsigned int width, unsigned int height, astra_chromium_surface_t *surface);
    int (*storage_set)(const char *origin, const char *key, const char *value);
    int (*storage_get)(const char *origin, const char *key, char *value, unsigned int capacity);
} astra_chromium_platform_t;

int astra_chromium_platform_init(astra_chromium_platform_t *platform);

#endif
