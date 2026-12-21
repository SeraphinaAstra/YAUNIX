/* Entry from Open Firmware: r5 = client interface handler. Linked and run at
 * its physical address. */
    .section .text.start, "ax"
    .globl _start
_start:
    lis     1, boot_stack_top@ha
    addi    1, 1, boot_stack_top@l
    li      0, 0
    stwu    0, -16(1)          /* terminate the back chain */
    mr      3, 5
    bl      boot_main
1:  b       1b

/* Inside the image (not .bss): the kernel's .bss will overwrite the memory
 * behind the image, but the boot stage's data must survive until the kernel
 * has copied it. */
    .section .bootdata, "aw", @progbits
    .align 4
    .space  8192
boot_stack_top:
