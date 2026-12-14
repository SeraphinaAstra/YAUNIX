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
int  of_find_ohci(uint32_t *bases, int max);   /* MMIO addresses; returns count */
uint32_t of_timebase_hz(void);
/* After takeover: send of_putc/of_getc to our own drivers instead. */
void of_redirect(void (*put)(char), int (*get)(void));
void of_hex(uint32_t v);
void *of_claim(uint32_t size, uint32_t align);   /* NULL on failure */
int  of_framebuffer(struct fbinfo *fb);   /* 0 on success */
void of_quiesce(void);

#endif
