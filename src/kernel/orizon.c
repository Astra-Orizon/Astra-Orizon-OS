/*
 * ORIZON boot frontend.
 *
 * This is deliberately a separate C translation unit, selected by GRUB. It
 * reuses Astra's kernel implementation and drivers, but changes the initial
 * operating experience to the native 3D ORIZON gateway.
 */
#define ASTRA_ORIZON_MODE 1
#include "kernel.c"
