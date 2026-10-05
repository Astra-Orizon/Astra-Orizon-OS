#include "astra_native.h"

int astra_main(const astra_native_api_t *api) {
    static const char message[] = "Hello from a freestanding C program running natively on Astra!";

    if (!api || api->abi_version != ASTRA_NATIVE_ABI_VERSION)
        return 2;

    api->writeln(message);
    api->writeln("No Linux syscall, process, service, or host bridge was used.");
    return api->memory_mb() >= 32u ? 0 : 3;
}
