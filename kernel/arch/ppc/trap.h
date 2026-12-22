#ifndef YAUNIX_PPC_TRAP_H
#define YAUNIX_PPC_TRAP_H

void trap_install(void);   /* once the kernel runs at its own address */

/* How many exceptions are being handled. exc_dispatch counts it; code that leaves
 * a handler without returning (proc_finish) has to reset it. */
extern int exc_depth;

#endif
