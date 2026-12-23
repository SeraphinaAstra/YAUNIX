#ifndef YAUNIX_PPC_RAMFS_H
#define YAUNIX_PPC_RAMFS_H
#include <stdint.h>

int  ramfs_init(void);            /* -1 if out of memory */
/* Add a directory, or a file whose bytes stay where they are (nothing is
 * copied). Missing directories on the way are made. 0 ok, -1 out of memory or a
 * name clash. */
int  ramfs_add_dir(const char *path);
int  ramfs_add_file(const char *path, const void *data, uint32_t len);
/* The bytes of a file: 0 ok, -1 no such file, -2 not a
 * plain file. */
int  ramfs_image(const char *path, const uint8_t **data, uint32_t *len);
void ramfs_ls(const char *path);
void ramfs_cat(const char *path);

#endif
