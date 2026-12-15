ENTRY(_start)
PHDRS { kernel PT_LOAD FLAGS(7); }
SECTIONS
{
    . = 0x01000000;
    .text   : { KEEP(*(.text.start)) *(.text*) _etext = .; } :kernel
    .rodata : { *(.rodata*) }
    .data   : { *(.data*) *(.sdata*) }
    .ksyms  : { *(.ksyms) }
    .bss    : {
        __bss_start = .;
        *(.sbss*) *(.bss*) *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    }
    _end = .;
}
