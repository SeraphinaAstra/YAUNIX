/* A read-only tree of built-in files, held in yanix's VFS. */
#include <fs/vfs.h>
#include <kernel.h>
#include <libk/string.h>
#include <stdint.h>
#include "console.h"
#include "kheap.h"
#include "ramfs.h"

extern vfs_node_t *g_vfs_root;    /* kernel/fs/vfs/vfs.c */

static ssize_t ram_read(vfs_node_t *node, unsigned int off, void *buf,
                        size_t size, int flags)
{
    (void)flags;
    if (off >= node->filelength)
        return 0;
    if (size > node->filelength - off)
        size = node->filelength - off;
    memcpy(buf, (const char *)(uintptr_t)node->offset + off, size);
    return size;
}

int ramfs_init(void)
{
    /* vfs_setupnode does not check kmalloc, so this must run on a fresh heap */
    g_vfs_root = vfs_setupnode("", VFS_DIRECTORY, 0, 0, 0, 0, 0,
                               0, 0, 0, 0, 0, 0, 0, 0);
    if (!g_vfs_root)
        return -1;
    g_vfs_root->parent = g_vfs_root;
    return 0;                  /* the files come from the RAM disk (initrd.c) */
}

/* ---- adding files from the RAM disk -------------------------------- */

static char *dup_name(const char *s, unsigned len)
{
    char *d = kmalloc(len + 1);

    if (d) {
        memcpy(d, s, len);
        d[len] = 0;
    }
    return d;
}

static vfs_node_t *child(vfs_node_t *dir, const char *name, unsigned len)
{
    for (vfs_node_t *n = dir->dirlist; n; n = n->nextnode)
        if (strlen(n->name) == len && !memcmp(n->name, name, len))
            return n;
    return 0;
}

/* Walk path from the root, making missing directories. Returns the node of the
 * last component, created as a file of len bytes at data if data is set (and
 * not there yet), otherwise as a directory. NULL: out of memory, or a clash. */
static vfs_node_t *add_path(const char *path, const void *data, uint32_t len)
{
    vfs_node_t *dir = g_vfs_root, *n = 0;

    while (*path == '/')
        path++;
    while (*path) {
        unsigned l = 0;
        int last;
        char *name;

        while (path[l] && path[l] != '/')
            l++;
        last = !path[l] || !path[l + 1];
        n = child(dir, path, l);
        if (n && (last ? data || n->type != VFS_DIRECTORY : n->type != VFS_DIRECTORY))
            return 0;                                 /* a file where a directory is needed, or twice */
        if (!n) {
            name = dup_name(path, l);
            if (!name)
                return 0;
            n = vfs_setupnode(name, last && data ? VFS_FILE : VFS_DIRECTORY, 0, 0, 0,
                              last && data ? len : 0, last && data ? (uintptr_t)data : 0,
                              0, 0, 0, last && data ? ram_read : 0, 0, 0, 0, 0);
            if (!n)
                return 0;
            vfs_node_t **slot = &dir->dirlist;

            while (*slot)
                slot = &(*slot)->nextnode;
            *slot = n;
            n->parent = dir;
        }
        dir = n;
        path += l;
        while (*path == '/')
            path++;
    }
    return n;
}

int ramfs_add_dir(const char *path)
{
    return add_path(path, 0, 0) ? 0 : -1;
}

int ramfs_add_file(const char *path, const void *data, uint32_t len)
{
    return data && add_path(path, data, len) ? 0 : -1;
}

static vfs_node_t *find_node(const char *path)
{
    char abs[64];
    unsigned i = 0;

    /* there is no working directory yet: everything is relative to / */
    if (path[0] != '/')
        abs[i++] = '/';
    while (*path && i < sizeof abs - 1)
        abs[i++] = *path++;
    abs[i] = 0;
    return vfs_find_path(abs);
}

static vfs_node_t *lookup(const char *path)
{
    vfs_node_t *n = find_node(path);

    if (!n) {
        con_puts("no such file: ");
        con_puts(path);
        con_putc('\n');
    }
    return n;
}

int ramfs_image(const char *path, const uint8_t **data, uint32_t *len)
{
    vfs_node_t *n = find_node(path);

    if (!n)
        return -1;
    if (n->type != VFS_FILE || n->read != ram_read)
        return -2;                                    /* not a file in the RAM filesystem */
    *data = (const uint8_t *)(uintptr_t)n->offset;
    *len = n->filelength;
    return 0;
}

void ramfs_ls(const char *path)
{
    vfs_node_t *n = lookup(path);

    if (!n)
        return;
    if (n->type != VFS_DIRECTORY) {
        con_puts(n->name);
        con_putc('\n');
        return;
    }
    for (n = n->dirlist; n; n = n->nextnode) {
        con_puts(n->name);
        con_puts(n->type == VFS_DIRECTORY ? "/\n" : "\n");
    }
}

void ramfs_cat(const char *path)
{
    vfs_node_t *n = lookup(path);
    char buf[32];
    unsigned int off = 0;
    ssize_t got;

    if (!n)
        return;
    if (!n->read) {
        con_puts("not a file\n");
        return;
    }
    while ((got = n->read(n, off, buf, sizeof buf, 0)) > 0) {
        for (ssize_t i = 0; i < got; i++)
            con_putc(buf[i]);
        off += got;
    }
}

/* What vfs.c needs from parts of the kernel that are not ported yet. */
/* Only reached for relative paths; the prompt always passes absolute ones. */
task_t *get_current_task(void)
{
    return 0;
}
