#ifndef PPC_PMM_H
#define PPC_PMM_H
#include <stdint.h>

#define PAGE_SIZE 4096u
/* Only RAM that the kernel maps directly (see layout.h) is handed out. */
#define PMM_LIMIT 0x30000000u

struct memregion {
    uint32_t base, size;
};

/* Call once. Frees the given RAM, then keeps back everything in the reserved list. */
void pmm_init(const struct memregion *ram, int nram,
              const struct memregion *reserved, int nreserved);
/* Physically contiguous pages: a physical address, 0 if none (page 0 is never
 * given out). The kernel reaches it at phys_to_virt(address). */
uint32_t pmm_alloc(uint32_t pages);
/* Same, with the first page a multiple of align_pages. */
uint32_t pmm_alloc_aligned(uint32_t pages, uint32_t align_pages);
int pmm_free(uint32_t addr, uint32_t pages);     /* 0 ok, -1 rejected */
uint32_t pmm_free_pages(void);
int pmm_ready(void);
void pmm_selftest(void);

#endif
