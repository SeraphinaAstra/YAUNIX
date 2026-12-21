/* The kernel proper, built first as a flat binary (see the Makefile). */
    .section .kernel, "a", @progbits
    .balign 4096
    .globl kernel_blob
kernel_blob:
    .incbin "build/kernel.bin"
    .globl kernel_blob_end
kernel_blob_end:
