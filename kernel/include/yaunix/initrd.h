#ifndef YAUNIX_INITRD_H
#define YAUNIX_INITRD_H
#include <stdint.h>

/* The RAM disk is a cpio archive ("newc"), built by tools/mkinitrd.py and linked
 * into the kernel image (fs/initrd_blob.S) until the boot chain is split (M2).
 * initrd_load adds its directories and regular files to the RAM filesystem; the
 * archive must stay in memory, nothing is copied. Returns the number of files,
 * or -1 if the archive is damaged or memory runs out (what was added stays). */
int initrd_load(const uint8_t *archive, uint32_t size);

/* The reader itself, with a callback per entry (path without leading slash;
 * is_dir; data and length for a file). A non-zero return stops it. Returns the
 * number of files, or -1 for a damaged archive. */
typedef int (*initrd_cb)(const char *path, int is_dir, const uint8_t *data, uint32_t len, void *ctx);
int initrd_walk(const uint8_t *archive, uint32_t size, initrd_cb cb, void *ctx);
void initrd_selftest(void);

extern const uint8_t initrd_start[], initrd_end[];

#endif
