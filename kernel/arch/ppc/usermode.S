/* Entering and leaving user mode.
 *
 * user_enter saves the kernel's callee-saved context (like setjmp) and takes the
 * same path as an exception return, with a trapframe built for the user
 * program. user_leave restores that context and "returns" from user_enter. */
#include "usermode.h"

    .section .text
    .globl user_enter
user_enter:                        /* r3 = struct kctx *, r4 = struct trapframe * */
    stw     1, KC_R1(3)
    stw     2, KC_R2(3)
    mflr    0
    stw     0, KC_LR(3)
    mfcr    0
    stw     0, KC_CR(3)
    stmw    13, KC_GPR13(3)
    mr      3, 4                   /* exc_restore wants the frame in r3 */
    b       exc_restore

    .globl user_leave
user_leave:                        /* r3 = struct kctx *, r4 = status */
    mr      5, 3
    mr      3, 4                   /* the value user_enter returns */
    lwz     1, KC_R1(5)
    lwz     2, KC_R2(5)
    lwz     0, KC_LR(5)
    mtlr    0
    lwz     0, KC_CR(5)
    mtcr    0
    lmw     13, KC_GPR13(5)
    mfmsr   0                      /* the exception entry runs with RI set; the
                                    * code we return to had it clear */
    li      6, 2
    andc    0, 0, 6
    mtmsr   0
    isync
    blr
