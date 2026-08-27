#ifndef ASTRA_NATIVE_H
#define ASTRA_NATIVE_H

typedef unsigned int astra_u32;

#define ASTRA_NATIVE_ABI_VERSION 1u

/* Bootstrap ABI for trusted, freestanding Astra ELF32 programs. */
typedef struct astra_native_api {
    astra_u32 abi_version;
    void (*write)(const char *text, astra_u32 length);
    void (*writeln)(const char *text);
    astra_u32 (*memory_mb)(void);
} astra_native_api_t;

typedef int (*astra_native_entry_t)(const astra_native_api_t *api);

#endif
