#ifndef YAUNIX_PPC_VM_H
#define YAUNIX_PPC_VM_H
#include <stdint.h>

/* Kernel virtual memory beyond the BAT-mapped RAM window: 128 MB at 0xf0000000,
 * mapped page by page. The truth is a software page table; the hardware's
 * hashed table is a cache that the DSI/ISI handler fills on demand. */
#define VM_BASE  0xf0000000u
#define VM_END   0xf8000000u

#define VM_WRITE   2u       /* otherwise read-only */
#define VM_NOCACHE 4u       /* uncached and guarded, for device registers */

void vm_init(void);          /* after pmm_init */
int  vm_map(uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot);   /* 0 ok */
int  vm_unmap(uint32_t va, uint32_t pages);                             /* 0 ok */
int  vm_protect(uint32_t va, uint32_t pages, uint32_t prot);            /* 0 ok */
uint32_t vm_resolve(uint32_t va);   /* physical address, 0 if unmapped */

/* Called by the DSI/ISI handler: 1 if repaired, so the access is retried. */
int  vm_fault(uint32_t addr, int write, int fetch);
/* Optional: asked first when no mapping allows the access; return 1 after
 * having mapped or unprotected the page. */
extern int (*vm_fault_hook)(uint32_t page, int write);

uint32_t vm_htab_phys(void);
uint32_t vm_htab_used(void);
void vm_selftest(void);

#endif
