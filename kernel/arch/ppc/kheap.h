#ifndef YAUNIX_PPC_KHEAP_H
#define YAUNIX_PPC_KHEAP_H
#include <stddef.h>

int   kheap_init(void *base, size_t size);
void *kmalloc(size_t size);      /* NULL when out of memory */
int   kfree(void *ptr);          /* -1 if ptr is not an allocation */

#endif
