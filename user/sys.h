/* The whole "libc" of the M1 test programs: system calls and a few helpers.
 * The convention is in abi/yaunix/syscall.h: number in r0, arguments in r3 to r8,
 * result in r3; on an error CR0[SO] is set and r3 is a positive errno. */
#ifndef USER_SYS_H
#define USER_SYS_H
#include <stdint.h>
#include <yaunix/errno.h>
#include <yaunix/syscall.h>

/* Returns the result, or minus the errno. */
static inline long syscall3(long nr, long a, long b, long c)
{
    register long r0 __asm__("r0") = nr;
    register long r3 __asm__("r3") = a;
    register long r4 __asm__("r4") = b;
    register long r5 __asm__("r5") = c;
    uint32_t cr;

    __asm__ volatile("sc\n\tmfcr %1" : "+r"(r3), "=r"(cr) : "r"(r0), "r"(r4), "r"(r5)
                     : "memory", "cc");
    return (cr & 0x10000000u) ? -r3 : r3;
}

static inline long write(int fd, const void *buf, unsigned long len)
{
    return syscall3(SYS_write, fd, (long)buf, len);
}

static inline long read(int fd, void *buf, unsigned long len)
{
    return syscall3(SYS_read, fd, (long)buf, len);
}

static inline void *sbrk_to(void *addr)          /* brk(addr): the new break, or the old one on failure */
{
    return (void *)syscall3(SYS_brk, (long)addr, 0, 0);
}

static inline void print(const char *s)
{
    unsigned long n = 0;

    while (s[n])
        n++;
    write(1, s, n);
}

#endif
