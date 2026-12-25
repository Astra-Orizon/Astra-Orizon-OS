#ifndef ASTRA_CHROMIUM_ADAPTER_H
#define ASTRA_CHROMIUM_ADAPTER_H

#include "../kernel/astra_process.h"

/* Source pin for the locally vendored Chromium engine reference. */
#define ASTRA_CHROMIUM_SOURCE_REV "81d639ff0f"

typedef struct {
    const char *source_revision;
    unsigned int browser_pid;
    unsigned int renderer_pid;
    unsigned int gpu_pid;
    unsigned int network_pid;
} astra_chromium_runtime_t;

int astra_chromium_bind_processes(const astra_process_t *browser,
                                  const astra_process_t *renderer,
                                  const astra_process_t *gpu,
                                  const astra_process_t *network,
                                  astra_chromium_runtime_t *runtime);

#endif
