#ifndef YAUNIX_PPC_VM_H
#define YAUNIX_PPC_VM_H
#include <stdint.h>

/* Virtual memory. The truth is a software page table per address space; the
 * hardware's hashed table is one shared cache that the DSI/ISI handler fills on
 * demand. See docs/VM.md.
 *
 * Kernel space: 128 MB at 0xf0000000, mapped page by page (vm_map and friends).
 * User spaces: 0x00010000-0xbfffffff, one context each. The VSID of segment s
 * in context c is c * 16 + s; context 0 is the kernel, so its VSIDs are the
 * plain segment numbers set up by the boot stage. */
#define VM_BASE  0xf0000000u
#define VM_END   0xf8000000u

#define USER_BASE 0x00010000u       /* the first 64 KB are never mapped */
#define USER_END  0xc0000000u

#define VM_WRITE   2u       /* otherwise read-only */
#define VM_NOCACHE 4u       /* uncached and guarded, for device registers */
#define VM_USER    8u       /* user mode may access it (user spaces only, implied there) */

/* Rights seen by the CPU (segment registers have Ks = 0, Kp = 1):
 *   user, writable     PP 10   kernel rw, user rw
 *   user, read-only    PP 11   kernel r,  user r
 *   kernel, writable   PP 00   kernel rw, user none
 *   kernel, read-only  PP 11   kernel r,  user r (the kernel has none yet) */
struct aspace {
    uint32_t *pgdir;         /* first level of the software table (virtual address) */
    uint32_t dir_phys;       /* the same, physical */
    uint32_t ctx;            /* 0 = kernel */
    uint32_t lo, hi;         /* the range that may be mapped */
};

void vm_init(void);          /* after pmm_init */

struct aspace *aspace_kernel(void);
struct aspace *aspace_current(void);    /* the one whose segment registers are loaded */
struct aspace *aspace_create(void);     /* a new, empty user space; NULL if out of memory */
/* Give back every page still mapped (the space owns its frames), the tables and
 * the context, and remove its hashed-table entries. Not for the kernel space. */
void aspace_destroy(struct aspace *as);
/* Return 0 on success, -1 on failure (and nothing is left half mapped by
 * aspace_map). Unmapping and protecting never free frames; destroy does. */
int  aspace_map(struct aspace *as, uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot);
int  aspace_unmap(struct aspace *as, uint32_t va, uint32_t pages);
int  aspace_protect(struct aspace *as, uint32_t va, uint32_t pages, uint32_t prot);
uint32_t aspace_resolve(struct aspace *as, uint32_t va);   /* physical address, 0 if unmapped */
/* Like aspace_resolve, but 0 also when write is set and the page is read-only. */
uint32_t aspace_access(struct aspace *as, uint32_t va, int write);
/* Load segment registers 0-11 for as (NULL: back to the kernel's own). */
void aspace_activate(struct aspace *as);

/* The kernel's own space (the old interface). */
int  vm_map(uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot);   /* 0 ok */
int  vm_unmap(uint32_t va, uint32_t pages);                             /* 0 ok */
int  vm_protect(uint32_t va, uint32_t pages, uint32_t prot);            /* 0 ok */
uint32_t vm_resolve(uint32_t va);   /* physical address, 0 if unmapped */

/* Called by the DSI/ISI handler: 1 if repaired, so the access is retried.
 * Addresses below 0xc0000000 belong to the current user space, the rest to the
 * kernel's. Only a fault that the software table has an answer for is repaired. */
int  vm_fault(uint32_t addr, int write, int fetch);
/* Optional: asked first when no mapping allows the access; return 1 after
 * having mapped or unprotected the page. */
extern int (*vm_fault_hook)(uint32_t page, int write);

uint32_t vm_htab_phys(void);
uint32_t vm_htab_used(void);
/* For the tests: the second word of the hashed entry for va in as, 0 if there is
 * none (PP is its low two bits); and how many entries belong to context ctx. */
uint32_t vm_htab_lookup(struct aspace *as, uint32_t va);
uint32_t vm_htab_count_ctx(uint32_t ctx);
void vm_selftest(void);
void aspace_selftest(void);

#endif
