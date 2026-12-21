/* Minimal IEEE 1275 client interface. Only valid while OF owns the MMU. */
#include <stdint.h>
#include "of.h"

static of_entry_t of_entry;
static int of_stdin, of_stdout;
static void (*own_put)(char);
static int (*own_get)(void);

int of_call(const char *service, int nargs, int nret, uint32_t *a)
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

    if (own_put) {
        own_put(c);
        return;
    }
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
    if (own_get)
        return own_get();

    char c;
    uint32_t a[3] = { of_stdin, (uint32_t)&c, 1 };

    return of_call("read", 3, 1, a) == 1 ? (unsigned char)c : -1;
}

void of_exit(void)
{
    uint32_t a[1];

    if (own_put) {
        of_puts("firmware is gone; hold the power button\n");
        return;
    }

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

void of_redirect(void (*put)(char), int (*get)(void))
{
    own_put = put;
    own_get = get;
}

static int tree(const char *service, int node)
{
    uint32_t a[1] = { node };
    int r = of_call(service, 1, 1, a);

    return r == -1 ? 0 : r;
}

uint32_t of_child(uint32_t node) { return tree("child", node); }
uint32_t of_peer(uint32_t node) { return tree("peer", node); }

static void scan(int node, uint32_t *bases, int max, int *n)
{
    for (; node; node = tree("peer", node)) {
        uint32_t class = 0, regs[5 * 6];
        uint32_t a[4] = { node, (uint32_t)"assigned-addresses", (uint32_t)regs,
                          sizeof regs };

        if (prop(node, "class-code", &class) == 0 && class == 0x0c0310) {
            int len = of_call("getprop", 4, 1, a);

            /* entries are phys.hi, phys.mid, phys.lo, size.hi, size.lo */
            for (int i = 0; len > 0 && i + 5 <= len / 4; i += 5)
                if ((regs[i] & 0xff) == 0x10 && *n < max) {
                    bases[(*n)++] = regs[i + 2];
                    break;
                }
        }
        scan(tree("child", node), bases, max, n);
    }
}

int of_find_ohci(uint32_t *bases, int max)
{
    int n = 0;

    scan(tree("peer", 0), bases, max, &n);
    return n;
}

uint32_t of_timebase_hz(void)
{
    uint32_t b[1] = { (uint32_t)"/cpus/@0" }, hz = 0;
    int cpu = of_call("finddevice", 1, 1, b);

    if (cpu == -1 || prop(cpu, "timebase-frequency", &hz)) {
        uint32_t c[1] = { (uint32_t)"/cpus" };

        for (cpu = tree("child", of_call("finddevice", 1, 1, c)); cpu; cpu = tree("peer", cpu))
            if (!prop(cpu, "timebase-frequency", &hz))
                break;
    }
    return hz ? hz : 33000000;
}

int of_memory(struct memregion *r, int max)
{
    uint32_t root[1] = { (uint32_t)"/" }, mem[1] = { (uint32_t)"/memory" };
    uint32_t cells[2 * 16], ac = 1, sc = 1;
    int top = of_call("finddevice", 1, 1, root);
    int node = of_call("finddevice", 1, 1, mem), n = 0;

    prop(top, "#address-cells", &ac);
    prop(top, "#size-cells", &sc);
    if (node == -1 || ac != 1 || sc != 1)
        return 0;

    uint32_t a[4] = { node, (uint32_t)"reg", (uint32_t)cells, sizeof cells };
    int len = of_call("getprop", 4, 1, a);

    if (len > (int)sizeof cells)
        len = sizeof cells;
    for (int i = 0; i + 2 <= len / 4 && n < max; i += 2)
        if (cells[i + 1])                /* empty slots have size 0 */
            r[n].base = cells[i], r[n++].size = cells[i + 1];
    return n;
}

/* Claim memory at exactly addr; returns the address, or 0 if the firmware refuses. */
uint32_t of_claim(uint32_t addr, uint32_t size)
{
    uint32_t a[3] = { addr, size, 0 };
    int r = of_call("claim", 3, 1, a);

    return r == -1 ? 0 : (uint32_t)r;
}
