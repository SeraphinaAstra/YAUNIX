/* Text console drawn straight into the framebuffer, using yanix's font. */
#include "fb.h"

uint8_t *font_getchar(unsigned char c);   /* kernel/drivers/video/font.c */

static struct fbinfo fb;
static uint32_t col, row;

static void pixel(uint32_t x, uint32_t y, int on)
{
    uintptr_t p = fb.addr + y * fb.linebytes;

    if (fb.depth == 8)                    /* OF palette: 0 black, 15 white */
        ((volatile uint8_t *)p)[x] = on ? 15 : 0;
    else if (fb.depth == 15 || fb.depth == 16)
        ((volatile uint16_t *)p)[x] = on ? 0xffff : 0;
    else
        ((volatile uint32_t *)p)[x] = on ? 0x00ffffff : 0;
}

static void clear(void)
{
    for (uint32_t y = 0; y < fb.height; y++)
        for (uint32_t x = 0; x < fb.width; x++)
            pixel(x, y, 0);
    col = row = 0;
}

void fb_init(const struct fbinfo *info)
{
    fb = *info;
    clear();
}

static void putc(char c)
{
    if (c == '\n' || (col + 1) * 10 > fb.width) {
        col = 0;
        row++;
    }
    if ((row + 1) * 16 > fb.height)
        clear();                          /* no scrolling yet */
    if (c == '\n')
        return;

    const uint8_t *g = font_getchar((unsigned char)c);
    if (g)
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 8; x++)
                pixel(col * 10 + x, row * 16 + y, g[y] & (0x80 >> x));
    col++;
}

void fb_puts(const char *s)
{
    while (*s)
        putc(*s++);
}

void fb_hex(uint32_t v)
{
    char s[11] = "0x";

    for (int i = 0; i < 8; i++)
        s[2 + i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    s[10] = 0;
    fb_puts(s);
}
