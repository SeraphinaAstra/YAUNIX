/* Reader for the RAM disk: a cpio archive in "newc" format (docs/USER.md
 * section 7). Everything in it is checked before it is used. The file data is
 * not copied; the tree points into the archive, which must stay where it is. */
#include <stdint.h>
#include <libk/string.h>
#include "initrd.h"
#include "printk.h"
#include "ramfs.h"
#include "selftest.h"

#define HDR      110u
#define S_IFMT   0170000u
#define S_IFREG  0100000u
#define S_IFDIR  0040000u

/* 8 hex digits, upper or lower case. -1 if anything else. */
static int hex8(const uint8_t *p, uint32_t *out)
{
    uint32_t v = 0;

    for (int i = 0; i < 8; i++) {
        uint8_t c = p[i];

        v <<= 4;
        if (c >= '0' && c <= '9')
            v |= c - '0';
        else if (c >= 'a' && c <= 'f')
            v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v |= c - 'A' + 10;
        else
            return -1;
    }
    *out = v;
    return 0;
}

/* The name without a leading "./" or "/"; NULL if it has a ".." component or
 * is empty after that (the entry "." is the root). */
static const char *clean(const char *n)
{
    const char *p;

    for (;;) {
        if (n[0] == '/')
            n++;
        else if (n[0] == '.' && n[1] == '/')
            n += 2;
        else
            break;
    }
    if (!n[0] || (n[0] == '.' && !n[1]))
        return 0;
    for (p = n; *p;) {
        if (p[0] == '.' && p[1] == '.' && (!p[2] || p[2] == '/'))
            return 0;
        while (*p && *p != '/')
            p++;
        if (*p == '/')
            p++;
    }
    return n;
}

int initrd_walk(const uint8_t *a, uint32_t size, initrd_cb cb, void *ctx)
{
    uint32_t pos = 0;
    int files = 0;

    for (;;) {
        uint32_t f[13], name_end, data, next;
        const char *name, *use;

        if (size < HDR || pos > size - HDR)
            return -1;                                   /* no trailer */
        if (a[pos] != '0' || a[pos + 1] != '7' || a[pos + 2] != '0' || a[pos + 3] != '7' ||
            a[pos + 4] != '0' || a[pos + 5] != '1')
            return -1;
        for (int i = 0; i < 13; i++)
            if (hex8(a + pos + 6 + 8 * i, &f[i]))
                return -1;
        /* f: 0 ino, 1 mode, 2 uid, 3 gid, 4 nlink, 5 mtime, 6 filesize, 7-10 dev, 11 namesize */
        if (!f[11] || f[11] > size - pos - HDR)
            return -1;
        name = (const char *)a + pos + HDR;
        if (name[f[11] - 1])
            return -1;                                   /* the name must end with its NUL */
        name_end = pos + HDR + f[11];
        if (name_end > 0xfffffffcu)
            return -1;
        data = (name_end + 3) & ~3u;
        if (data > size || f[6] > size - data)
            return -1;
        if (!strcmp(name, "TRAILER!!!"))
            return files;
        use = clean(name);
        if (!use && strcmp(name, ".") && strcmp(name, "./") &&
            strcmp(name, "/") && name[0])
            return -1;                                   /* ".." or the like */
        if (use && (f[1] & S_IFMT) == S_IFREG) {
            if (cb(use, 0, a + data, f[6], ctx))
                return -1;
            files++;
        } else if (use && (f[1] & S_IFMT) == S_IFDIR) {
            if (cb(use, 1, 0, 0, ctx))
                return -1;
        }                                                /* other kinds are skipped */
        next = data + f[6];
        if (next > 0xfffffffcu)
            return -1;
        next = (next + 3) & ~3u;
        if (next > size)
            return -1;
        pos = next;
    }
}

static int add_to_ramfs(const char *path, int is_dir, const uint8_t *data, uint32_t len, void *ctx)
{
    (void)ctx;
    return is_dir ? ramfs_add_dir(path) : ramfs_add_file(path, data, len);
}

int initrd_load(const uint8_t *a, uint32_t size)
{
    return initrd_walk(a, size, add_to_ramfs, 0);
}

/* ---- self-test ------------------------------------------------------- */

static uint8_t arc[1024];

static const char hexd[] = "0123456789abcdef";

/* Append one entry; returns the new length. */
static uint32_t put(uint32_t pos, const char *name, uint32_t mode, const char *data, uint32_t len)
{
    uint32_t nl = strlen(name) + 1, f[13] = { 1, mode, 0, 0, 1, 0, len, 0, 0, 0, 0, nl, 0 };

    memcpy(arc + pos, "070701", 6);
    for (int i = 0; i < 13; i++)
        for (int d = 0; d < 8; d++)
            arc[pos + 6 + i * 8 + d] = hexd[(f[i] >> (28 - 4 * d)) & 15];
    memcpy(arc + pos + HDR, name, nl);
    pos = (pos + HDR + nl + 3) & ~3u;
    memcpy(arc + pos, data, len);
    return (pos + len + 3) & ~3u;
}

struct seen {
    int files, dirs;
    uint32_t bytes;
};

static int count(const char *path, int is_dir, const uint8_t *data, uint32_t len, void *ctx)
{
    struct seen *s = ctx;

    (void)path; (void)data;
    if (is_dir)
        s->dirs++;
    else
        s->files++, s->bytes += len;
    return 0;
}

void initrd_selftest(void)
{
    const char *test_name = "initrd self-test";
    int bad = 0;
    struct seen s = { 0, 0, 0 };
    uint32_t n;

    n = put(0, ".", 040755, "", 0);
    n = put(n, "bin", 040755, "", 0);
    n = put(n, "bin/a", 0100755, "hello", 5);                /* odd sizes test the padding */
    n = put(n, "./b", 0100644, "xyz", 3);
    n = put(n, "empty", 0100644, "", 0);
    n = put(n, "link", 0120777, "bin/a", 5);                 /* a symlink is skipped */
    put(n, "TRAILER!!!", 0, "", 0);
    FAIL_IF(initrd_walk(arc, sizeof arc, count, &s) != 3);
    FAIL_IF(s.files != 3 || s.dirs != 1 || s.bytes != 8);

    /* damage that must be refused */
    for (int k = 0; k < 6; k++) {
        uint32_t m = put(0, "bin/a", 0100755, "hello", 5);

        put(m, "TRAILER!!!", 0, "", 0);
        s.files = s.dirs = 0;
        switch (k) {
        case 0: arc[3] = 'x'; break;                          /* magic */
        case 1: arc[6 + 8 * 6 + 3] = 'g'; break;              /* not hex */
        case 2: memcpy(arc + 6 + 8 * 6, "ffffff00", 8); break; /* file size past the end */
        case 3: memcpy(arc + 6 + 8 * 11, "ffffffff", 8); break; /* name size past the end */
        case 4: memcpy(arc + HDR, "../a", 5); break;         /* leaves the tree */
        default: arc[HDR + 5] = 'x'; break;                   /* name without its NUL */
        }
        FAIL_IF(initrd_walk(arc, sizeof arc, count, &s) != -1);
        FAIL_IF(initrd_walk(arc, 120, count, &s) != -1);      /* cut short */
    }
    FAIL_IF(initrd_walk(arc, 0, count, &s) != -1);
    printk("%s: %s\n", test_name, bad ? "FAILED" : "ok");
}
