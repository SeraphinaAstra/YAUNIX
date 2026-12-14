/* The part of yanix's debug.h that portable code needs, without the x86 bits. */
#ifndef DEBUG_H
#define DEBUG_H
void debug_print(char *str);
void debug_print_hex(unsigned int val);
#endif
