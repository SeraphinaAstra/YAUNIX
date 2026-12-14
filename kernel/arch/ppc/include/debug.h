/* The part of yanix's debug.h that portable code needs, without the x86 bits. */
#ifndef DEBUG_H
#define DEBUG_H
#include <kernel.h>
#include <libk/string.h>

#define debug_printk(...) printk(__VA_ARGS__)
void debug_print(char *str);
void debug_print_hex(unsigned int val);
void printk_hd(void *ptr, size_t size);
#endif
