#ifndef YAUNIX_FUZZ_H
#define YAUNIX_FUZZ_H
#include <stdint.h>

/* Randomised checks of the address spaces, uaccess, the system call entry and
 * user mode, with a fixed seed so a failure can be repeated. scale multiplies
 * the number of rounds (1 takes a few seconds under QEMU). Prints at most about
 * ten failures and then "fuzz: ok (seed N)" or "fuzz: FAILED ...". See
 * docs/FUZZ.md. Run from the prompt: fuzz [seed [scale]]. */
void fuzz(uint32_t seed, uint32_t scale);

#endif
