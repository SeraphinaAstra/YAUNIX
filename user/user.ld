/* Static user programs start at 0x10000000 (docs/USER.md section 1). */
ENTRY(_start)
SECTIONS
{
    . = 0x10000000;
    .text   : { *(.text.start) *(.text*) }
    .rodata : { *(.rodata*) }
    .data   : { *(.data*) *(.sdata*) }
    .bss    : { *(.sbss*) *(.bss*) *(COMMON) }
}
