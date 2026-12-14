#ifndef YAUNIX_PPC_RAMFS_H
#define YAUNIX_PPC_RAMFS_H

int  ramfs_init(void);            /* -1 if out of memory */
void ramfs_ls(const char *path);
void ramfs_cat(const char *path);

#endif
