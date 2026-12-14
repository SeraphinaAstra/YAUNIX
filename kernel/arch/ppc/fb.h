#ifndef YAUNIX_PPC_FB_H
#define YAUNIX_PPC_FB_H
#include <stdint.h>

struct fbinfo { uint32_t addr, width, height, linebytes, depth; };

void fb_init(const struct fbinfo *info);
void fb_putc(char c);
void fb_puts(const char *s);
void fb_hex(uint32_t v);

#endif
