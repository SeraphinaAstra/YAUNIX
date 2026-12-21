/* Kernel virtual memory: software page tables plus the hashed page table.
 *
 * Software table: two levels over 32-bit addresses (1024 x 1024 x 4 KiB).
 * An entry is the physical page address with flags in the low bits.
 * Hashed table (HTAB): what the CPU walks. It is only a cache. A miss raises
 * DSI/ISI, vm_fault() copies the entry over from the software table and the
 * access is retried. Entries may be thrown away at any time.
 *
 * Only the kernel's own segments exist so far, with VSID = segment number
 * (set in boot/mmu.S). See docs/VM.md. */
#include <stdint.h>
#include "layout.h"
#include "pmm.h"
#include "printk.h"
#include "vm.h"

#define HTAB_BYTES   (256u * 1024)     /* 4096 groups of 8 entries */
#define PTEG_WORDS   16                /* a group is 64 bytes */

#define SP_P   1u                      /* software entry: present */
#define SP_W   VM_WRITE
#define SP_NC  VM_NOCACHE

static volatile uint32_t *htab;        /* virtual address of the table */
static uint32_t htab_phys, nptegs;
static uint32_t *pgdir;
static unsigned victim;                /* round robin when a group is full */

int (*vm_fault_hook)(uint32_t page, int write);

static void zero_page(void *p)
{
    volatile uint32_t *w = p;

    for (unsigned i = 0; i < PAGE_SIZE / 4; i++)
        w[i] = 0;
}

static void tlb_inval(uint32_t va)
{
    __asm__ volatile("sync; tlbie %0; eieio; tlbsync; sync" :: "r"(va) : "memory");
}

/* ---- hashed table ---------------------------------------------------- */

static uint32_t vsid_of(uint32_t va) { return va >> 28; }

static uint32_t hash_of(uint32_t va)
{
    return (vsid_of(va) & 0x7ffff) ^ ((va >> 12) & 0xffff);
}

static volatile uint32_t *group(uint32_t hash)
{
    return htab + (hash & (nptegs - 1)) * PTEG_WORDS;
}

static uint32_t pte_word0(uint32_t va, int secondary)
{
    return 0x80000000u | vsid_of(va) << 7 | (secondary ? 0x40u : 0) |
           ((va >> 22) & 0x3f);
}

/* Drop any entry for va, and the CPU's cached copy of it. */
static void htab_remove(uint32_t va)
{
    uint32_t h = hash_of(va);

    for (int sec = 0; sec < 2; sec++) {
        volatile uint32_t *g = group(sec ? ~h : h);
        uint32_t want = pte_word0(va, sec);

        for (int i = 0; i < 8; i++)
            if (g[i * 2] == want) {
                g[i * 2] = 0;
                __asm__ volatile("sync" ::: "memory");
            }
    }
    tlb_inval(va);
}

/* Copy a software entry into the hashed table. */
static void htab_insert(uint32_t va, uint32_t sw)
{
    uint32_t h = hash_of(va);
    uint32_t pp = (sw & SP_W) ? 2 : 3;                 /* rw, or read-only */
    uint32_t wimg = (sw & SP_NC) ? 0x28 : 0x10;        /* I|G, or coherent */
    uint32_t word1 = (sw & ~0xfffu) | 0x100 | wimg | pp;   /* R set */
    volatile uint32_t *g = 0;
    uint32_t word0 = 0;

    htab_remove(va);
    for (int sec = 0; sec < 2 && !g; sec++) {
        volatile uint32_t *c = group(sec ? ~h : h);

        for (int i = 0; i < 8; i++)
            if (!(c[i * 2] & 0x80000000u)) {
                g = c + i * 2;
                word0 = pte_word0(va, sec);
                break;
            }
    }
    if (!g) {                  /* both groups full: evict. The software table
                                * still has the victim, it just faults back in. */
        g = group(h) + (victim++ & 7) * 2;
        g[0] = 0;
        word0 = pte_word0(va, 0);
    }
    g[1] = word1;
    __asm__ volatile("eieio" ::: "memory");
    g[0] = word0;
    __asm__ volatile("sync; isync" ::: "memory");
}

uint32_t vm_htab_phys(void) { return htab_phys; }

uint32_t vm_htab_used(void)
{
    uint32_t n = 0;

    for (uint32_t i = 0; i < nptegs * 8; i++)
        n += htab[i * 2] >> 31;
    return n;
}

/* ---- software table -------------------------------------------------- */

static uint32_t *slot(uint32_t va, int create)
{
    uint32_t d = pgdir[va >> 22];

    if (!(d & SP_P)) {
        if (!create)
            return 0;
        uint32_t p = pmm_alloc(1);

        if (!p)
            return 0;
        zero_page(phys_to_virt(p));
        pgdir[va >> 22] = d = p | SP_P;
    }
    return (uint32_t *)phys_to_virt(d & ~0xfffu) + (va >> 12 & 1023);
}

/* Give back the second-level table of va's 4 MB block if nothing is in it. */
static void release_table(uint32_t va)
{
    uint32_t d = pgdir[va >> 22];
    uint32_t *t;

    if (!(d & SP_P))
        return;
    t = phys_to_virt(d & ~0xfffu);
    for (int i = 0; i < 1024; i++)
        if (t[i])
            return;
    pgdir[va >> 22] = 0;
    pmm_free(d & ~0xfffu, 1);
}

static int range_ok(uint32_t va, uint32_t pages)
{
    return !(va & 0xfff) && pages && va >= VM_BASE && va < VM_END &&
           pages <= (VM_END - va) / PAGE_SIZE;
}

int vm_map(uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot)
{
    uint32_t done = 0;

    if (!pgdir || !range_ok(va, pages) || (pa & 0xfff))
        return -1;
    for (; done < pages; done++) {
        uint32_t *s = slot(va + done * PAGE_SIZE, 1);

        if (!s || *s)
            break;                           /* no memory, or already mapped */
        *s = (pa + done * PAGE_SIZE) | SP_P | (prot & (SP_W | SP_NC));
    }
    if (done == pages)
        return 0;
    vm_unmap(va, done);                      /* undo */
    return -1;
}

int vm_unmap(uint32_t va, uint32_t pages)
{
    int bad = 0;

    if (!pgdir || !range_ok(va, pages))
        return -1;
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t a = va + i * PAGE_SIZE, *s = slot(a, 0);

        if (!s || !*s) {
            bad = -1;
            continue;
        }
        *s = 0;
        htab_remove(a);
    }
    for (uint32_t b = va >> 22; b <= (va + (pages - 1) * PAGE_SIZE) >> 22; b++)
        release_table(b << 22);
    return bad;
}

int vm_protect(uint32_t va, uint32_t pages, uint32_t prot)
{
    int bad = 0;

    if (!pgdir || !range_ok(va, pages))
        return -1;
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t a = va + i * PAGE_SIZE, *s = slot(a, 0);

        if (!s || !*s) {
            bad = -1;
            continue;
        }
        *s = (*s & ~(uint32_t)(SP_W | SP_NC)) | (prot & (SP_W | SP_NC));
        htab_remove(a);                      /* refilled with the new rights */
    }
    return bad;
}

uint32_t vm_resolve(uint32_t va)
{
    uint32_t *s;

    if (!pgdir || va < VM_BASE || va >= VM_END)
        return 0;
    s = slot(va & ~0xfffu, 0);
    return s && *s ? (*s & ~0xfffu) | (va & 0xfff) : 0;
}

int vm_fault(uint32_t addr, int write, int fetch)
{
    (void)fetch;                             /* no page-level execute rights yet */
    if (!pgdir || addr < VM_BASE || addr >= VM_END)
        return 0;
    for (int tries = 0; tries < 2; tries++) {
        uint32_t page = addr & ~0xfffu, *s = slot(page, 0);
        uint32_t sw = s ? *s : 0;

        if ((sw & SP_P) && (!write || (sw & SP_W))) {
            htab_insert(page, sw);
            return 1;
        }
        if (!vm_fault_hook || !vm_fault_hook(page, write))
            return 0;
    }
    return 0;
}

void vm_init(void)
{
    uint32_t pages = HTAB_BYTES / PAGE_SIZE, pa = pmm_alloc_aligned(pages, pages);
    uint32_t dir = pmm_alloc(1);

    if (!pa || !dir) {
        printk("<3>vm: no memory for the page tables\n");
        return;
    }
    htab = phys_to_virt(pa);
    htab_phys = pa;
    nptegs = HTAB_BYTES / (PTEG_WORDS * 4);
    for (uint32_t i = 0; i < HTAB_BYTES / 4; i++)
        htab[i] = 0;
    pgdir = phys_to_virt(dir);
    zero_page(pgdir);
    __asm__ volatile("sync; mtsdr1 %0; isync" :: "r"(pa | (HTAB_BYTES / 65536 - 1)));
    for (uint32_t a = 0; a < 0x40000; a += 0x1000)       /* drop stale translations */
        __asm__ volatile("tlbie %0" :: "r"(a));
    __asm__ volatile("sync; tlbsync; sync; isync");
    printk("vm: hashed page table, %u KB at %08x; kernel map %08x-%08x\n",
           HTAB_BYTES >> 10, pa, VM_BASE, VM_END);
}

/* ---- self-test ------------------------------------------------------- */

static volatile int hook_calls;   /* changed from the fault handler */

static int test_hook(uint32_t page, int write)
{
    hook_calls++;
    if (page == VM_BASE + 0x100000) {                    /* demand mapping */
        uint32_t pa = pmm_alloc(1);

        if (!pa)
            return 0;
        zero_page(phys_to_virt(pa));
        return vm_map(page, pa, 1, VM_WRITE) == 0;
    }
    if (page == VM_BASE + 0x1000 && write)               /* unprotect on write */
        return vm_protect(page, 1, VM_WRITE) == 0;
    return 0;
}

/* Say which check failed, not just that one did. */
#define CHECK(c) do { if (c) { printk("vm self-test: line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

void vm_selftest(void)
{
    uint32_t free0 = pmm_free_pages(), used0 = vm_htab_used(), pa[8] = { 0 };
    volatile uint32_t *v = (volatile uint32_t *)VM_BASE;
    int bad = 0;

    if (!pgdir) {
        printk("vm self-test: skipped (no page tables)\n");
        return;
    }
    for (int i = 0; i < 8; i++) {
        pa[i] = pmm_alloc(1);
        CHECK(!pa[i]);
    }
    if (bad) {
        printk("vm self-test: FAILED (out of memory)\n");
        return;
    }

    /* scattered physical pages behind consecutive virtual ones */
    for (int i = 0; i < 8; i++)
        CHECK(vm_map(VM_BASE + i * PAGE_SIZE, pa[i], 1, VM_WRITE) != 0);
    CHECK(vm_map(VM_BASE, pa[1], 1, VM_WRITE) != -1);        /* double map refused */
    for (int i = 0; i < 8; i++)
        v[i * 1024] = 0x1000 + i;                            /* DSI, fill, retry */
    for (int i = 0; i < 8; i++)
        CHECK(*(volatile uint32_t *)phys_to_virt(pa[i]) != 0x1000u + i);
    for (int i = 0; i < 8; i++)
        CHECK(vm_resolve(VM_BASE + i * PAGE_SIZE + 12) != pa[i] + 12);
    CHECK(vm_resolve(VM_BASE + 0x200000) != 0);

    /* read-only: reads work, a write faults, the hook unprotects, it retries */
    vm_fault_hook = test_hook;
    hook_calls = 0;
    CHECK(vm_protect(VM_BASE + 0x1000, 1, 0) != 0);
    CHECK(v[1024] != 0x1001);
    CHECK(hook_calls != 0);
    v[1024] = 0xbeef;
    CHECK(hook_calls != 1);
    CHECK(*(volatile uint32_t *)phys_to_virt(pa[1]) != 0xbeef);

    /* an unmapped page: the hook maps it on the first touch */
    CHECK(v[0x100000 / 4] != 0);
    CHECK(hook_calls != 2);
    uint32_t demand = vm_resolve(VM_BASE + 0x100000);

    CHECK(!demand);
    vm_fault_hook = 0;

    /* take it all down again; nothing may be left behind */
    CHECK(vm_unmap(VM_BASE, 8) != 0);
    CHECK(vm_unmap(VM_BASE + 0x100000, 1) != 0);
    CHECK(vm_unmap(VM_BASE, 1) != -1);                       /* already gone */
    CHECK(vm_resolve(VM_BASE) != 0);
    for (int i = 0; i < 8; i++)
        CHECK(pmm_free(pa[i], 1) != 0);
    CHECK(demand && pmm_free(demand, 1) != 0);
    CHECK(pmm_free_pages() != free0);
    CHECK(vm_htab_used() != used0);
    printk("vm self-test: %s\n", bad ? "FAILED" : "ok");
}
