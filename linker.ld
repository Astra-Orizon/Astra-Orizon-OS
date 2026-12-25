ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    /* The kernel now has a large static runtime (USB rings, Lua arena and
     * framebuffer). Loading it at 1 MiB collides with UEFI allocations on
     * real firmware and OVMF, so keep the whole image in conventional RAM. */
    /* Keep the image below the first UEFI-reserved regions on typical PCs. */
    . = 128M;

    .text :
    {
        *(.multiboot)
        *(.text*)
    } :text

    .rodata :
    {
        *(.rodata*)
    } :rodata

    .data :
    {
        *(.data*)
    } :data

    .bss :
    {
        *(.bss*)
        *(COMMON)
    } :data

    __kernel_end = .;

    /DISCARD/ :
    {
        *(.comment)
        *(.eh_frame)
        *(.note*)
    }
}
