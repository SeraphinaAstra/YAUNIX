/* Registers saved by the exception entry (exc.S). Offsets are shared with the
 * assembly. */
#ifndef YAUNIX_PPC_TRAPFRAME_H
#define YAUNIX_PPC_TRAPFRAME_H

#define TF_SRR0   128
#define TF_SRR1   132
#define TF_LR     136
#define TF_CTR    140
#define TF_CR     144
#define TF_XER    148
#define TF_DAR    152
#define TF_DSISR  156
#define TF_VEC    160
#define TF_SIZE   176

#ifndef __ASSEMBLER__
#include <stdint.h>

struct trapframe {
    uint32_t gpr[32];
    uint32_t srr0, srr1, lr, ctr, cr, xer, dar, dsisr, vec;
    uint32_t pad[3];
};
_Static_assert(sizeof(struct trapframe) == TF_SIZE, "trapframe layout");
#endif

#endif
