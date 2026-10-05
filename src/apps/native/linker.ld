ENTRY(astra_main)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    . = 0x02000000;

    .text :
    {
        *(.text*)
        *(.rodata*)
    } :text

    .data :
    {
        *(.data*)
        *(.bss*)
        *(COMMON)
    } :data

    /DISCARD/ :
    {
        *(.comment)
        *(.eh_frame)
        *(.note*)
    }
}
