/* A read-only tree of built-in files, held in yanix's VFS. */
#include <fs/vfs.h>
#include <kernel.h>
#include <libk/string.h>
#include <stdint.h>
#include "of.h"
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

/* Append a child to dir. data == NULL makes a directory. */
static vfs_node_t *add(vfs_node_t *dir, char *name, const char *data)
{
    vfs_node_t *n = vfs_setupnode(name, data ? VFS_FILE : VFS_DIRECTORY, 0, 0, 0,
                                  data ? strlen(data) : 0, (uintptr_t)data,
                                  0, 0, 0, data ? ram_read : 0, 0, 0, 0, 0);
    vfs_node_t **slot = &dir->dirlist;

    while (*slot)
        slot = &(*slot)->nextnode;
    *slot = n;
    n->parent = dir;
    return n;
}

int ramfs_init(void)
{
    /* vfs_setupnode does not check kmalloc, so this must run on a fresh heap */
    g_vfs_root = vfs_setupnode("", VFS_DIRECTORY, 0, 0, 0, 0, 0,
                               0, 0, 0, 0, 0, 0, 0, 0);
    if (!g_vfs_root)
        return -1;
    g_vfs_root->parent = g_vfs_root;

    add(g_vfs_root, "README",
        "YAUNIX: a small Unix-like system for PowerPC, forked from yanix.\n");
    add(add(g_vfs_root, "etc", 0), "motd", "Welcome to YAUNIX.\n");
    return 0;
}

static vfs_node_t *lookup(const char *path)
{
    char abs[64];
    unsigned i = 0;

    /* there is no working directory yet: everything is relative to / */
    if (path[0] != '/')
        abs[i++] = '/';
    while (*path && i < sizeof abs - 1)
        abs[i++] = *path++;
    abs[i] = 0;
    path = abs;

    vfs_node_t *n = vfs_find_path(path);

    if (!n) {
        of_puts("no such file: ");
        of_puts(path);
        of_putc('\n');
    }
    return n;
}

void ramfs_ls(const char *path)
{
    vfs_node_t *n = lookup(path);

    if (!n)
        return;
    if (n->type != VFS_DIRECTORY) {
        of_puts(n->name);
        of_putc('\n');
        return;
    }
    for (n = n->dirlist; n; n = n->nextnode) {
        of_puts(n->name);
        of_puts(n->type == VFS_DIRECTORY ? "/\n" : "\n");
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
        of_puts("not a file\n");
        return;
    }
    while ((got = n->read(n, off, buf, sizeof buf, 0)) > 0) {
        for (ssize_t i = 0; i < got; i++)
            of_putc(buf[i]);
        off += got;
    }
}

/* What vfs.c needs from parts of the kernel that are not ported yet. */
int printk(const char *__restrict fmt, ...)
{
    of_puts(fmt);                 /* no formatting yet */
    return 0;
}

/* Only reached for relative paths; the prompt always passes absolute ones. */
task_t *get_current_task(void)
{
    return 0;
}
