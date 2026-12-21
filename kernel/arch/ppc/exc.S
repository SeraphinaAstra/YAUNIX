/* Exception entry and return.
 *
 * A vector stub (trap.c) saves r3 in SPRG1, loads the vector number into r3
 * and jumps to exc_common with translation off. SPRG0 holds the physical top
 * of the exception stack. We save every register in a trapframe there, switch
 * translation on, and call exc_dispatch(frame) in C. When it returns, we turn
 * translation off again, restore everything and rfi.
 *
 * One exception stack, no nesting yet: a fault inside a handler ends in the
 * crash dump. */
#include "layout.h"
#include "trapframe.h"

    .section .text
    .globl exc_common
exc_common:
    mtsprg  2, 4
    mfsprg  4, 0                   /* physical top of the exception stack */
    addi    4, 4, -TF_SIZE         /* r4 = frame, physical */
    stw     0, 0(4)
    stw     1, 4(4)
    stw     2, 8(4)
    stw     3, TF_VEC(4)           /* the stub left the vector in r3 */
    mfsprg  0, 1
    stw     0, 12(4)               /* the original r3 */
    mfsprg  0, 2
    stw     0, 16(4)               /* the original r4 */
    stmw    5, 20(4)
    mfsrr0  0
    stw     0, TF_SRR0(4)
    mfsrr1  0
    stw     0, TF_SRR1(4)
    mflr    0
    stw     0, TF_LR(4)
    mfctr   0
    stw     0, TF_CTR(4)
    mfcr    0
    stw     0, TF_CR(4)
    mfxer   0
    stw     0, TF_XER(4)
    mfdar   0
    stw     0, TF_DAR(4)
    mfdsisr 0
    stw     0, TF_DSISR(4)

    li      0, 0
    stw     0, -16(4)              /* back chain of the C frame, physical */
    addis   3, 4, KERNEL_BASE >> 16    /* r3 = frame, virtual */
    addi    1, 3, -16
    lis     5, exc_virt@ha
    addi    5, 5, exc_virt@l
    mtsrr0  5
    li      6, 0x1032              /* ME, IR, DR, RI */
    mtsrr1  6
    rfi

exc_virt:
    bl      exc_dispatch           /* r3 = frame; recoverable ones return */
    addi    3, 1, 16

    .globl exc_restore
exc_restore:
    /* Leave virtual mode by rfi to the physical copy of the code: with
     * translation off, the next instruction is fetched from a physical
     * address, so the program counter has to change at the same time. */
    mfmsr   0
    lis     4, 0
    ori     4, 4, 0x8032           /* EE, IR, DR, RI */
    andc    0, 0, 4
    mtsrr1  0
    lis     5, exc_real@ha
    addi    5, 5, exc_real@l
    addis   5, 5, -(KERNEL_BASE >> 16)   /* its physical address */
    mtsrr0  5
    rfi

exc_real:
    addis   3, 3, -(KERNEL_BASE >> 16)   /* the frame, physical */
    lwz     0, TF_SRR0(3)
    mtsrr0  0
    lwz     0, TF_SRR1(3)
    mtsrr1  0
    lwz     0, TF_LR(3)
    mtlr    0
    lwz     0, TF_CTR(3)
    mtctr   0
    lwz     0, TF_CR(3)
    mtcr    0
    lwz     0, TF_XER(3)
    mtxer   0
    lmw     5, 20(3)
    lwz     0, 0(3)
    lwz     1, 4(3)
    lwz     2, 8(3)
    lwz     4, 16(3)
    lwz     3, 12(3)
    rfi
