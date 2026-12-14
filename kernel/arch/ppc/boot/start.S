/* Entry from Open Firmware: r5 = client interface handler. */
    .section .text.start, "ax"
    .globl _start
_start:
    lis     1, stack_top@ha
    addi    1, 1, stack_top@l
    li      0, 0
    stwu    0, -16(1)          /* terminate the back chain */

    lis     8, __bss_start@ha
    addi    8, 8, __bss_start@l
    lis     9, __bss_end@ha
    addi    9, 9, __bss_end@l
1:  cmplw   8, 9
    bge     2f
    stw     0, 0(8)
    addi    8, 8, 4
    b       1b

2:  mr      3, 5
    bl      kmain
3:  b       3b

    .section .bss
    .align 4
    .space  16384
stack_top:
