/* System call numbers. Shared by the kernel and (from M3) mlibc's abis/yaunix:
 * no kernel includes here. Number 0 is never valid.
 *
 * Convention: `sc` with the number in r0 and arguments in r3 to r8. The result
 * comes back in r3. On error CR0[SO] is set and r3 is a positive errno; on
 * success SO is clear. See docs/USER.md section 3. */
#ifndef YAUNIX_ABI_SYSCALL_H
#define YAUNIX_ABI_SYSCALL_H

#define SYS_exit   1    /* exit(status) */
#define SYS_read   2    /* read(fd, buf, len) */
#define SYS_write  3    /* write(fd, buf, len) */
#define SYS_brk    4    /* brk(addr) */

#define SYS_COUNT  5    /* one past the last number */

#endif
