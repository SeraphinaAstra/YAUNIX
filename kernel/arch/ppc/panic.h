#ifndef PPC_PANIC_H
#define PPC_PANIC_H
#include <stdint.h>

/* Print one "  address name+offset" line. */
void print_address(uint32_t addr);
/* Follow the stack back chain from sp, printing each caller. */
void backtrace(uint32_t sp);

_Noreturn void panic(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#define assert(x) \
    ((x) ? (void)0 : panic("assertion failed: %s (%s:%d)", #x, __FILE__, __LINE__))

#endif
