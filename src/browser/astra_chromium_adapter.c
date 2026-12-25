#include "astra_chromium_adapter.h"

static int valid(const astra_process_t *process){
    return process && process->pid && process->state;
}

int astra_chromium_bind_processes(const astra_process_t *browser,
                                  const astra_process_t *renderer,
                                  const astra_process_t *gpu,
                                  const astra_process_t *network,
                                  astra_chromium_runtime_t *runtime){
    if(!valid(browser)||!valid(renderer)||!valid(gpu)||!valid(network)||!runtime)return 0;
    runtime->source_revision=ASTRA_CHROMIUM_SOURCE_REV;
    runtime->browser_pid=browser->pid;
    runtime->renderer_pid=renderer->pid;
    runtime->gpu_pid=gpu->pid;
    runtime->network_pid=network->pid;
    return 1;
}
