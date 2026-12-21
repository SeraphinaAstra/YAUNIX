/* Low-level exception path. Reached from a vector stub with translation off,
 * r3 = vector. No return yet: the crash dump is all there is. */
    .section .text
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
