#ifndef YAUNIX_PPC_CONSOLE_H
#define YAUNIX_PPC_CONSOLE_H
#include <stdint.h>

/* Screen and keyboard. Call con_init() once the framebuffer is known. */
void con_init(const void *fb_info);
void con_putc(char c);
void con_puts(const char *s);
void con_hex(uint32_t v);
int  con_getc(void);              /* -1 if no key is waiting */

#endif
