#ifndef YAUNIX_ELF_H
#define YAUNIX_ELF_H
#include <stdint.h>
#include "proc.h"

/* ELF32 big-endian PowerPC executables (docs/USER.md section 6). */

#define ELF_MAX_LOADS 8
#define ELF_LIMIT     0xb0000000u     /* segments must end below this; the stack is above */

/* Map the loadable segments of the image into p's (so far empty) user space and
 * set p->heap_base and p->brk. 0 ok and *entry set; -ENOEXEC if the file is not
 * an acceptable executable (nothing has been mapped then); -ENOMEM if memory ran
 * out (what was mapped stays; destroy the process). The image is not modified. */
int elf_load(struct proc *p, const uint8_t *img, uint32_t len, uint32_t *entry);

void elf_selftest(void);

#endif
