/* The kernel's saved context while a user program runs (usermode.S). Like a
 * jmp_buf: r1, r2, LR, CR and the callee-saved registers r13-r31. */
#ifndef YAUNIX_PPC_USERMODE_H
#define YAUNIX_PPC_USERMODE_H

#define KC_R1     0
#define KC_R2     4
#define KC_LR     8
#define KC_CR     12
#define KC_GPR13  16              /* r13..r31, 19 words */
#define KC_SIZE   92

#define MSR_PR    0x4000
#define MSR_USER  0x5032          /* ME, PR, IR, DR, RI; EE and FP off */

#ifndef __ASSEMBLER__
#include <stdint.h>
#include "trapframe.h"

struct kctx {
    uint32_t r1, r2, lr, cr, gpr13[19];
};
_Static_assert(sizeof(struct kctx) == KC_SIZE, "kctx layout");

/* Save the kernel's context in k and enter user mode with the registers of tf.
 * Returns, as setjmp does, when user_leave is called on the same k, with the
 * status it gave. */
int user_enter(struct kctx *k, const struct trapframe *tf) __attribute__((returns_twice));
/* Go back to the context saved by user_enter. Needs the kernel to be in control
 * (called from the exception handler). */
_Noreturn void user_leave(struct kctx *k, int status);
#endif

#endif
