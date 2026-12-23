/* The RAM disk, as built by tools/mkinitrd.py, kept in the kernel image. */
    .section .rodata.initrd, "a"
    .balign 4
    .globl initrd_start
    .globl initrd_end
initrd_start:
    .incbin "initrd.cpio"
initrd_end:
