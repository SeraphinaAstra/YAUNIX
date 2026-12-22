#ifndef PPC_PRINTK_H
#define PPC_PRINTK_H
#include <stdarg.h>
#include <stddef.h>

/* Supports %d %i %u %x %X %p %s %c %%, the flags - and 0, a width, and the
 * lengths l, ll and z. Like C's: always terminates, returns the full length. */
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

/* A leading "<0>".."<7>" sets the level (KERN_* in kernel.h). Everything is
 * logged; debug messages ("<7>") are not shown on the console. */
int printk(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* Raw bytes (a user program's output) to the log and the screen. No formatting,
 * no level; NUL bytes are dropped. */
void printk_write(const char *s, size_t n);
void dmesg(void);
void printk_selftest(void);

#endif
