/* The console: text on the framebuffer, keys from the USB keyboard. */
#include "console.h"
#include "fb.h"
#include "usb.h"

static int ready;

void con_init(const void *fb_info)
{
    fb_init(fb_info);
    ready = 1;
}

void con_putc(char c)
{
    if (ready)
        fb_putc(c);
}

void con_puts(const char *s)
{
    while (*s)
        con_putc(*s++);
}

void con_hex(uint32_t v)
{
    con_puts("0x");
    for (int i = 28; i >= 0; i -= 4)
        con_putc("0123456789abcdef"[(v >> i) & 15]);
}

int con_getc(void)
{
    return usb_getc();
}
