#ifndef YAUNIX_KSYSCALL_H
#define YAUNIX_KSYSCALL_H
#include "trapframe.h"

/* Handle an `sc` from user mode: the number is in r0, the arguments in r3-r8;
 * the result goes back into the trapframe (r3, and CR0[SO] on error). */
void syscall_dispatch(struct trapframe *tf);

#endif
