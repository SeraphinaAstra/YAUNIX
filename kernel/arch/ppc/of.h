#ifndef YAUNIX_PPC_OF_H
#define YAUNIX_PPC_OF_H

#include <stdint.h>
#include "fb.h"

typedef int (*of_entry_t)(void *);

void of_init(of_entry_t entry);
void of_putc(char c);
void of_puts(const char *s);
int  of_getc(void);              /* -1 if no key is waiting */
void of_exit(void);
void of_hex(uint32_t v);
void *of_claim(uint32_t size, uint32_t align);   /* NULL on failure */
int  of_framebuffer(struct fbinfo *fb);   /* 0 on success */
void of_quiesce(void);

#endif
