#ifndef YAUNIX_UACCESS_H
#define YAUNIX_UACCESS_H
#include <stdint.h>

/* The only place where the kernel touches user memory (docs/USER.md section 4).
 * They work on the address space of the running process (current_proc).
 *
 * The rule is check, then copy: with one CPU and no interrupts a page cannot
 * vanish in between. Every page of the range must be mapped (and writable for
 * copy_to_user) before a single byte moves, so a failed call copies nothing.
 * The copy goes through the kernel's own mapping of the physical pages, not the
 * user addresses: the framebuffer and USB BATs cover parts of the user range
 * (segments 8 and 9) and would be hit instead of the user's pages.
 *
 * When M5 brings interrupts and several tasks this becomes a fault-fixup table;
 * keep all user access in here so there is one place to change.
 *
 * Return 0, or -EFAULT: not inside [USER_BASE, USER_END), wraps, or a page is
 * missing or has the wrong rights. */
int user_range_ok(uint32_t addr, uint32_t len, int write);   /* 0 or -EFAULT */
int copy_from_user(void *dst, uint32_t src, uint32_t len);
int copy_to_user(uint32_t dst, const void *src, uint32_t len);
/* Copy the NUL-terminated string at src, at most max bytes with the NUL. 0 ok;
 * -EFAULT; -ERANGE if there is no NUL in the first max bytes. On failure dst may
 * hold part of the string. */
int strncpy_from_user(char *dst, uint32_t src, uint32_t max);

void uaccess_selftest(void);

#endif
