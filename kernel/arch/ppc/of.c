/* Minimal IEEE 1275 client interface. Only valid while OF owns the MMU. */
#include <stdint.h>
#include "of.h"

static of_entry_t of_entry;
static int of_stdin, of_stdout;

static int of_call(const char *service, int nargs, int nret, uint32_t *a)
{
    struct { const char *service; int nargs, nret; uint32_t cell[8]; } p;
    int i;

    p.service = service;
    p.nargs = nargs;
    p.nret = nret;
    for (i = 0; i < nargs; i++)
        p.cell[i] = a[i];
    if (of_entry(&p) != 0)
        return -1;
    return nret ? (int)p.cell[nargs] : 0;
}

void of_init(of_entry_t entry)
{
    uint32_t a[4];
    int chosen;

    of_entry = entry;
    a[0] = (uint32_t)"/chosen";
    chosen = of_call("finddevice", 1, 1, a);

    a[0] = chosen;
    a[1] = (uint32_t)"stdout";
    a[2] = (uint32_t)&of_stdout;
    a[3] = sizeof of_stdout;
    of_call("getprop", 4, 1, a);

    a[1] = (uint32_t)"stdin";
    a[2] = (uint32_t)&of_stdin;
    of_call("getprop", 4, 1, a);
}

void of_putc(char c)
{
    uint32_t a[3];

    if (c == '\n')
        of_putc('\r');
    a[0] = of_stdout;
    a[1] = (uint32_t)&c;
    a[2] = 1;
    of_call("write", 3, 1, a);
}

void of_puts(const char *s)
{
    while (*s)
        of_putc(*s++);
}

int of_getc(void)
{
    char c;
    uint32_t a[3] = { of_stdin, (uint32_t)&c, 1 };

    return of_call("read", 3, 1, a) == 1 ? (unsigned char)c : -1;
}

void of_exit(void)
{
    uint32_t a[1];

    of_call("exit", 0, 0, a);
}

static int prop(int node, const char *name, uint32_t *out)
{
    uint32_t a[4] = { node, (uint32_t)name, (uint32_t)out, 4 };

    return of_call("getprop", 4, 1, a) == 4 ? 0 : -1;
}

static int fb_from(int node, struct fbinfo *fb)
{
    return prop(node, "address", &fb->addr) || prop(node, "width", &fb->width) ||
           prop(node, "height", &fb->height) || prop(node, "depth", &fb->depth) ||
           prop(node, "linebytes", &fb->linebytes) ? -1 : 0;
}

int of_framebuffer(struct fbinfo *fb)
{
    uint32_t a[1] = { of_stdout };
    uint32_t b[1] = { (uint32_t)"screen" };

    if (fb_from(of_call("instance-to-package", 1, 1, a), fb) == 0)
        return 0;
    return fb_from(of_call("finddevice", 1, 1, b), fb);
}

void of_quiesce(void)
{
    uint32_t a[1];

    of_call("quiesce", 0, 0, a);
}

void of_hex(uint32_t v)
{
    of_puts("0x");
    for (int i = 28; i >= 0; i -= 4)
        of_putc("0123456789abcdef"[(v >> i) & 15]);
}

void *of_claim(uint32_t size, uint32_t align)
{
    uint32_t a[4] = { 0, size, align };
    int r = of_call("claim", 3, 1, a);

    return r == -1 ? 0 : (void *)(uintptr_t)r;
}
