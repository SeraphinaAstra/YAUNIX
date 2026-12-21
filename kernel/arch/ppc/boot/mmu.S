/* The last thing the boot stage does: take the MMU from Open Firmware and jump
 * into the kernel at its virtual address. Runs in real mode, so addresses here
 * are physical, which is what this code is linked at.
 *
 * void mmu_enter(uint32_t segs, uint32_t fb_batu, uint32_t fb_batl,
 *                uint32_t entry, uint32_t arg)
 *   segs = number of 256 MB blocks of RAM to map at KERNEL_BASE (1..3)
 *   fb_batu/fb_batl = data BAT for the framebuffer (uncached, guarded) */
    .section .text
    .globl mmu_enter
mmu_enter:
    mfmsr   8
    rlwinm  8, 8, 0, 17, 15        /* interrupts off (EE) */
    mtmsr   8
    isync
    li      9, 0x70                /* IP, IR, DR */
    andc    10, 8, 9
    lis     11, 1f@h
    ori     11, 11, 1f@l
    mtsrr0  11
    mtsrr1  10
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
    /* RAM, 256 MB at a time: 0xc0000000 + n*256M -> n*256M, coherent, rw */
    lis     12, 0xc000
    ori     12, 12, 0x1ffe
    li      13, 0x12
    mtibatl 0, 13
    mtibatu 0, 12
    mtdbatl 0, 13
    mtdbatu 0, 12
    cmplwi  3, 1
    ble     2f
    lis     12, 0xd000
    ori     12, 12, 0x1ffe
    lis     13, 0x1000
    ori     13, 13, 0x12
    mtibatl 1, 13
    mtibatu 1, 12
    mtdbatl 1, 13
    mtdbatu 1, 12
    cmplwi  3, 2
    ble     2f
    lis     12, 0xe000
    ori     12, 12, 0x1ffe
    lis     13, 0x2000
    ori     13, 13, 0x12
    mtibatl 2, 13
    mtibatu 2, 12
    mtdbatl 2, 13
    mtdbatu 2, 12
2:  mtdbatl 3, 5                   /* framebuffer: identity, uncached, guarded */
    mtdbatu 3, 4
    sync
    isync
    /* segment registers: Kp set, VSID = segment number (kernel context 0) */
    lis     9, 0x2000
    li      10, 0
    li      11, 16
    mtctr   11
3:  mtsrin  9, 10
    addi    9, 9, 1
    addis   10, 10, 0x1000
    bdnz    3b
    sync
    isync
    mtsrr0  6                      /* the kernel, at its virtual address */
    mfmsr   8
    ori     8, 8, 0x1030           /* ME, IR, DR */
    mtsrr1  8
    mr      3, 7
    rfi
