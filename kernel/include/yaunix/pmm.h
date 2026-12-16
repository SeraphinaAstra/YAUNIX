#ifndef PPC_PMM_H
#define PPC_PMM_H
#include <stdint.h>

#define PAGE_SIZE 4096u
/* Only RAM mapped by the takeover BAT can be handed out for now. */
#define PMM_LIMIT 0x10000000u

struct memregion {
    uint32_t base, size;
};

/* Call once, after takeover: before that the firmware owns free memory.
 * Frees the given RAM, then keeps back everything in the reserved list. */
void pmm_init(const struct memregion *ram, int nram,
              const struct memregion *reserved, int nreserved);
/* Physically contiguous pages; returns 0 if none (page 0 is never given out). */
uint32_t pmm_alloc(uint32_t pages);
int pmm_free(uint32_t addr, uint32_t pages);     /* 0 ok, -1 rejected */
uint32_t pmm_free_pages(void);
int pmm_ready(void);
void pmm_selftest(void);

#endif
