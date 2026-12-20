/* Copy the Open Firmware device tree into a flattened device tree (FDT) blob.
 *
 * The blob is position independent (offsets only), so it stays valid when the
 * kernel moves to its own address space, and standard tools read it:
 *     dtc -I dtb -O dts blob
 * It is built in two passes: the first only measures, the second writes. Only
 * valid while Open Firmware is still running.
 */
#include <stdint.h>
#include "of.h"

#define FDT_MAGIC       0xd00dfeedu
#define FDT_BEGIN_NODE  1
#define FDT_END_NODE    2
#define FDT_PROP        3
#define FDT_END         9

#define HEADER_SIZE     40
#define RSVMAP_SIZE     16          /* just the terminating entry */
#define STRUCT_OFF      (HEADER_SIZE + RSVMAP_SIZE)
#define MAX_PROP        (64u * 1024)   /* bigger ones (driver code) are left out */

static struct {
    uint8_t *base;                  /* 0 while measuring */
    uint32_t st;                    /* bytes of structure block so far */
    uint32_t str_off;               /* where the strings start in the blob */
    uint32_t strs;                  /* string bytes: upper bound, then exact */
    uint32_t nodes, props, skipped;
} w;

static uint32_t len(const char *s)
{
    uint32_t n = 0;

    while (s[n])
        n++;
    return n;
}

static int same(const uint8_t *a, const char *b)
{
    while (*b && *a == (uint8_t)*b)
        a++, b++;
    return *a == (uint8_t)*b;
}

static void put32(uint32_t v)
{
    if (w.base)
        *(uint32_t *)(w.base + STRUCT_OFF + w.st) = v;
    w.st += 4;
}

static void pad4(uint32_t from)
{
    while ((w.st + from) & 3) {
        if (w.base)
            w.base[STRUCT_OFF + w.st + from] = 0;
        from++;
    }
    w.st += from;
}

/* Name as a string followed by padding. */
static void put_name(const char *s, uint32_t n)
{
    if (w.base) {
        uint8_t *d = w.base + STRUCT_OFF + w.st;

        for (uint32_t i = 0; i < n; i++)
            d[i] = s[i];
        d[n] = 0;
    }
    pad4(n + 1);
}

/* Offset of name in the string block, adding it if it is new. */
static uint32_t string_off(const char *name)
{
    uint32_t n = len(name) + 1;

    if (!w.base) {
        w.strs += n;                /* no sharing while measuring: an upper bound */
        return 0;
    }
    uint8_t *tab = w.base + w.str_off;

    for (uint32_t o = 0; o < w.strs; o += len((const char *)tab + o) + 1)
        if (same(tab + o, name))
            return o;
    for (uint32_t i = 0; i < n; i++)
        tab[w.strs + i] = name[i];
    w.strs += n;
    return w.strs - n;
}

static int skip_prop(const char *name)
{
    /* "name" is in the node name; "phandle" is added for every node */
    return same((const uint8_t *)name, "name") ||
           same((const uint8_t *)name, "phandle") ||
           same((const uint8_t *)name, "linux,phandle");
}

static void put_prop(uint32_t node, const char *name, uint32_t plen)
{
    put32(FDT_PROP);
    put32(plen);
    put32(string_off(name));
    if (w.base && plen) {
        uint32_t a[4] = { node, (uint32_t)name,
                          (uint32_t)(w.base + STRUCT_OFF + w.st), plen };

        of_call("getprop", 4, 1, a);
    }
    pad4(plen);
    w.props++;
}

static void do_node(uint32_t node, int root)
{
    char path[256], name[32], next[32];
    uint32_t a[3] = { node, (uint32_t)path, sizeof path - 1 };
    int n = of_call("package-to-path", 3, 1, a);
    const char *last = path;

    if (n < 0 || n >= (int)sizeof path)
        n = 0;
    path[n] = 0;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            last = p + 1;
    put32(FDT_BEGIN_NODE);
    put_name(root ? "" : last, root ? 0 : len(last));
    w.nodes++;

    put_prop(node, "phandle", 4);
    if (w.base)
        *(uint32_t *)(w.base + STRUCT_OFF + w.st - 4) = node;

    name[0] = 0;
    for (;;) {
        uint32_t b[3] = { node, (uint32_t)name, (uint32_t)next };

        if (of_call("nextprop", 3, 1, b) != 1)
            break;
        for (int i = 0; i < 32; i++)
            name[i] = next[i];
        if (skip_prop(name))
            continue;
        uint32_t c[2] = { node, (uint32_t)name };
        int plen = of_call("getproplen", 2, 1, c);

        if (plen < 0)
            continue;
        if ((uint32_t)plen > MAX_PROP) {
            w.skipped++;
            continue;
        }
        put_prop(node, name, plen);
    }
    for (uint32_t c = of_child(node); c; c = of_peer(c))
        do_node(c, 0);
    put32(FDT_END_NODE);
}

static void walk(void)
{
    uint32_t root = of_peer(0);            /* the peer of 0 is the root */

    w.st = w.strs = w.nodes = w.props = w.skipped = 0;
    if (root)
        do_node(root, 1);
    put32(FDT_END);
}

uint32_t of_tree_size(void)
{
    w.base = 0;
    walk();
    return STRUCT_OFF + w.st + w.strs;
}

int of_tree_build(void *buf, uint32_t size)
{
    uint32_t need = of_tree_size(), st = w.st;
    uint32_t *h = buf;

    if (size < need)
        return -1;
    w.base = buf;
    w.str_off = STRUCT_OFF + st;
    walk();
    w.base = 0;
    for (int i = 0; i < (int)(STRUCT_OFF / 4); i++)
        h[i] = 0;
    h[0] = FDT_MAGIC;
    h[1] = w.str_off + w.strs;               /* total size */
    h[2] = STRUCT_OFF;
    h[3] = w.str_off;
    h[4] = HEADER_SIZE;                      /* memory reservation map */
    h[5] = 17;                               /* version */
    h[6] = 16;                               /* last compatible version */
    h[7] = 0;                                /* boot CPU */
    h[8] = w.strs;
    h[9] = st;
    return h[1];
}

void of_tree_stats(uint32_t *nodes, uint32_t *props, uint32_t *skipped)
{
    *nodes = w.nodes, *props = w.props, *skipped = w.skipped;
}
