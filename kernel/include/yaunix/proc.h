#ifndef YAUNIX_PROC_H
#define YAUNIX_PROC_H
#include <stdint.h>
#include "vm.h"
#include "trapframe.h"
#include "usermode.h"

#define USER_STACK_TOP    0xc0000000u
#define USER_STACK_PAGES  16            /* 64 KB; the page below is never mapped */

/* One process at a time, run to completion (M1). */
struct proc {
    int pid;
    struct aspace *as;                  /* NULL once the process has finished */
    struct kctx kctx;                   /* where proc_finish returns to */
    struct trapframe tf;                /* what user mode starts with */
    uint32_t heap_base;                 /* first page above the program; brk(0) at the start */
    uint32_t brk;                       /* the current break */
    int status;
    int running;
};

extern struct proc *current_proc;       /* NULL when the kernel runs by itself */

/* A process with an empty user space and its stack mapped. NULL if out of memory. */
struct proc *proc_create(void);
/* Free the structure (and the space, if the process never ran). */
void proc_destroy(struct proc *p);
/* Map whole pages from the page containing va to cover len bytes, zeroed, then
 * copy len bytes of src to va. prot is VM_WRITE or 0. 0 ok, -1 out of memory or
 * the range is not available (nothing stays mapped from this call). */
int proc_map_bytes(struct proc *p, uint32_t va, const void *src, uint32_t len, uint32_t prot);
/* Run p in user mode from entry with stack pointer sp, until it exits or is
 * killed. Returns the exit status. The address space is gone afterwards. */
int proc_enter(struct proc *p, uint32_t entry, uint32_t sp);
/* The same, starting with the registers in regs (NULL: all zero). srr0, srr1 and
 * r1 are always set from entry, MSR_USER and sp. For the fuzzer. */
int proc_enter_regs(struct proc *p, uint32_t entry, uint32_t sp, const struct trapframe *regs);
extern int proc_verbose;                /* 0 silences the "killed" message */
/* End the running process: destroy its space and return from proc_enter. */
_Noreturn void proc_finish(int status);
/* A fault from user mode that could not be repaired: print what happened and
 * finish the process with status 0x80 | vector >> 8. */
_Noreturn void proc_fault(const struct trapframe *tf);

void proc_selftest(void);

#endif
