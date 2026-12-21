#ifndef YAUNIX_PPC_OF_H
#define YAUNIX_PPC_OF_H

#include <stdint.h>
#include "fb.h"
#include "pmm.h"

typedef int (*of_entry_t)(void *);

int of_call(const char *service, int nargs, int nret, uint32_t *a);
uint32_t of_claim(uint32_t addr, uint32_t size);
uint32_t of_child(uint32_t node);
uint32_t of_peer(uint32_t node);     /* of_peer(0) is the root */
/* Flattened device tree copy of the firmware's tree (see of_tree.c). */
uint32_t of_tree_size(void);
int of_tree_build(void *buf, uint32_t size);   /* blob size, or -1 */
void of_tree_stats(uint32_t *nodes, uint32_t *props, uint32_t *skipped);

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
int  of_framebuffer(struct fbinfo *fb);   /* 0 on success */
void of_quiesce(void);
int  of_memory(struct memregion *r, int max);   /* physical RAM; returns count */

#endif
