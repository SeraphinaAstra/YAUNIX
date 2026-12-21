/* Physical page allocator: one bit per page, first fit. Set bit = in use. */
#include "layout.h"
#include "pmm.h"
#include "printk.h"

#define NPAGES (PMM_LIMIT / PAGE_SIZE)

static uint32_t map[NPAGES / 32];
static uint32_t nfree;
static int ready;

static int used(uint32_t p)
{
    return map[p / 32] >> (p % 32) & 1;
}

static void set(uint32_t p, int in_use)
{
    if (used(p) == in_use)
        return;
    map[p / 32] ^= 1u << (p % 32);
    nfree += in_use ? -1 : 1;
}

/* Free RAM shrinks to whole pages; reserved ranges grow to whole pages. */
static void mark(struct memregion r, int in_use)
{
    uint64_t start = r.base, end = (uint64_t)r.base + r.size;

    if (end > PMM_LIMIT)
        end = PMM_LIMIT;
    if (in_use) {
        start /= PAGE_SIZE;
        end = (end + PAGE_SIZE - 1) / PAGE_SIZE;
    } else {
        start = (start + PAGE_SIZE - 1) / PAGE_SIZE;
        end /= PAGE_SIZE;
    }
    for (uint32_t p = start; p < end; p++)
        set(p, in_use);
}

void pmm_init(const struct memregion *ram, int nram,
              const struct memregion *reserved, int nreserved)
{
    for (uint32_t i = 0; i < NPAGES / 32; i++)
        map[i] = ~0u;
    nfree = 0;
    for (int i = 0; i < nram; i++)
        mark(ram[i], 0);
    for (int i = 0; i < nreserved; i++)
        mark(reserved[i], 1);
    set(0, 1);
    ready = 1;
}

uint32_t pmm_alloc(uint32_t pages)
{
    uint32_t run = 0;

    if (!ready || !pages || pages > nfree)
        return 0;
    for (uint32_t p = 0; p < NPAGES; p++) {
        run = used(p) ? 0 : run + 1;
        if (run == pages) {
            uint32_t first = p + 1 - pages;

            for (uint32_t i = first; i <= p; i++)
                set(i, 1);
            return first * PAGE_SIZE;
        }
    }
    return 0;
}

uint32_t pmm_alloc_aligned(uint32_t pages, uint32_t align_pages)
{
    if (!ready || !pages || !align_pages || pages > nfree)
        return 0;
    for (uint32_t first = 0; first + pages <= NPAGES; first += align_pages) {
        uint32_t i = 0;

        while (i < pages && !used(first + i))
            i++;
        if (i == pages) {
            for (i = 0; i < pages; i++)
                set(first + i, 1);
            return first * PAGE_SIZE;
        }
    }
    return 0;
}

int pmm_free(uint32_t addr, uint32_t pages)
{
    uint32_t first = addr / PAGE_SIZE;

    if (!ready || !addr || addr % PAGE_SIZE || !pages || first >= NPAGES ||
        pages > NPAGES - first)
        return -1;
    for (uint32_t p = first; p < first + pages; p++)
        if (!used(p))
            return -1;               /* double free */
    for (uint32_t p = first; p < first + pages; p++)
        set(p, 0);
    return 0;
}

uint32_t pmm_free_pages(void)
{
    return nfree;
}

int pmm_ready(void)
{
    return ready;
}

void pmm_selftest(void)
{
    if (!ready) {
        printk("page allocator self-test: skipped\n");
        return;
    }
    uint32_t before = nfree, a = pmm_alloc(1), b = pmm_alloc(16);
    int bad = !a || !b || a == b || nfree != before - 17;

    if (!bad) {
        /* the memory must really be there: write and read back every word */
        volatile uint32_t *w = phys_to_virt(b);

        for (uint32_t i = 0; i < 16 * PAGE_SIZE / 4; i++)
            w[i] = b + i * 4;
        for (uint32_t i = 0; i < 16 * PAGE_SIZE / 4; i++)
            bad |= w[i] != b + i * 4;
        bad |= pmm_free(a, 1) != 0;
        bad |= pmm_free(a, 1) != -1;
        bad |= pmm_free(b + 1, 1) != -1;
        bad |= pmm_free(b, 16) != 0;
        bad |= nfree != before;
    }
    bad |= pmm_alloc(NPAGES) != 0;
    printk("page allocator self-test: %s\n", bad ? "FAILED" : "ok");
}
