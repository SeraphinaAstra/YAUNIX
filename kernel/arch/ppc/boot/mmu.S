/* Taking the MMU from Open Firmware, and the low-level exception path.
 * Assumes the kernel and framebuffer are mapped virtual == physical. */
    .section .text

/* void mmu_takeover(uint32_t fb_batu, uint32_t fb_batl) */
    .globl mmu_takeover
mmu_takeover:
    mflr    0
    mfmsr   5
    rlwinm  5, 5, 0, 17, 15        /* interrupts off (EE) */
    mtmsr   5
    isync
    li      6, 0x70                /* IP, IR, DR */
    andc    7, 5, 6
    lis     8, 1f@h
    ori     8, 8, 1f@l
    mtsrr0  8
    mtsrr1  7
    rfi
1:  li      9, 0                   /* real mode: rewrite the BATs */
    mtibatu 0, 9
    mtibatu 1, 9
    mtibatu 2, 9
    mtibatu 3, 9
    mtdbatu 0, 9
    mtdbatu 1, 9
    mtdbatu 2, 9
    mtdbatu 3, 9
    isync
    li      10, 0x12               /* RAM: 0..256M, coherent, read/write */
    li      11, 0x1ffe
    mtibatl 0, 10
    mtibatu 0, 11
    mtdbatl 0, 10
    mtdbatu 0, 11
    mtdbatl 1, 4                   /* framebuffer: uncached, guarded */
    mtdbatu 1, 3
    sync
    isync
    ori     7, 7, 0x30
    lis     8, 2f@h
    ori     8, 8, 2f@l
    mtsrr0  8
    mtsrr1  7
    rfi
2:  mtlr    0
    blr

/* Reached from a vector stub with translation off, r3 = vector. No return. */
    .globl exc_common
exc_common:
    mfsrr0  4
    mfsrr1  5
    mfdar   6
    mfdsisr 7
    mflr    8
    mr      9, 1
    lis     1, crash_stack_top@ha
    addi    1, 1, crash_stack_top@l
    mfmsr   10
    ori     10, 10, 0x30
    mtsrr1  10
    lis     10, exception_report@h
    ori     10, 10, exception_report@l
    mtsrr0  10
    rfi

    .section .bss
    .align 4
    .space  4096
crash_stack_top:
    .space  16
