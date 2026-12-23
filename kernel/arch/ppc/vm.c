/* Virtual memory: address spaces, software page tables and the hashed page table.
 *
 * Software table (one per address space): two levels over 32-bit addresses
 * (1024 x 1024 x 4 KiB). An entry is the physical page address with flags in
 * the low bits.
 * Hashed table (HTAB, one for all spaces): what the CPU walks. It is only a
 * cache. A miss raises DSI/ISI, vm_fault() copies the entry over from the
 * software table of the right space and the access is retried. Entries may be
 * thrown away at any time.
 *
 * Context c, segment s has VSID c * 16 + s. Context 0 is the kernel's, whose
 * VSIDs are the segment numbers set up in boot/mmu.S. User spaces get 1, 2, ...
 * and a context is never handed out twice. See docs/VM.md. */
#include <stdint.h>
#include "layout.h"
#include "kheap.h"
#include "pmm.h"
#include "printk.h"
#include "selftest.h"
#include "vm.h"

#define HTAB_BYTES   (256u * 1024)     /* 4096 groups of 8 entries */
#define PTEG_WORDS   16                /* a group is 64 bytes */

#define SP_P   1u                      /* software entry: present */
#define SP_W   VM_WRITE
#define SP_NC  VM_NOCACHE
#define SP_U   VM_USER
#define SP_FLAGS (SP_W | SP_NC | SP_U)

#define USER_SEGS  12                  /* segments 0-11 are user, 12-15 kernel */
#define SR_KP      0x20000000u         /* Ks = 0, Kp = 1 */
#define MAX_CTX    (1u << 20)          /* 24-bit VSIDs, 16 segments each */

static volatile uint32_t *htab;        /* virtual address of the table */
static uint32_t htab_phys, nptegs;
static unsigned victim;                /* round robin when a group is full */

static struct aspace kas = { .lo = VM_BASE, .hi = VM_END };
static struct aspace *cur = &kas;
static uint32_t next_ctx = 1;

int (*vm_fault_hook)(uint32_t page, int write);

struct aspace *aspace_kernel(void) { return &kas; }
struct aspace *aspace_current(void) { return cur; }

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

static void tlb_flush_all(void)
{
    for (uint32_t a = 0; a < 0x40000; a += 0x1000)
        __asm__ volatile("tlbie %0" :: "r"(a));
    __asm__ volatile("sync; tlbsync; sync; isync" ::: "memory");
}

/* ---- hashed table ---------------------------------------------------- */

static uint32_t vsid_of(const struct aspace *as, uint32_t va)
{
    return as->ctx * 16 + (va >> 28);
}

static uint32_t hash_of(uint32_t vsid, uint32_t va)
{
    return (vsid & 0x7ffff) ^ ((va >> 12) & 0xffff);
}

static volatile uint32_t *group(uint32_t hash)
{
    return htab + (hash & (nptegs - 1)) * PTEG_WORDS;
}

static uint32_t pte_word0(uint32_t vsid, uint32_t va, int secondary)
{
    return 0x80000000u | vsid << 7 | (secondary ? 0x40u : 0) |
           ((va >> 22) & 0x3f);
}

/* Drop any entry for (vsid, va), and the CPU's cached copy of it. */
static void htab_remove(uint32_t vsid, uint32_t va)
{
    uint32_t h = hash_of(vsid, va);

    for (int sec = 0; sec < 2; sec++) {
        volatile uint32_t *g = group(sec ? ~h : h);
        uint32_t want = pte_word0(vsid, va, sec);

        for (int i = 0; i < 8; i++)
            if (g[i * 2] == want) {
                g[i * 2] = 0;
                __asm__ volatile("sync" ::: "memory");
            }
    }
    tlb_inval(va);
}

/* Copy a software entry into the hashed table. Page rights (PP):
 * user pages are 10 (rw) or 11 (r); kernel pages are 00 (kernel rw, user none)
 * or 11 (read-only). With Ks = 0 and Kp = 1 in every segment register, 10 would
 * let user mode write a kernel page. */
static void htab_insert(uint32_t vsid, uint32_t va, uint32_t sw)
{
    uint32_t h = hash_of(vsid, va);
    uint32_t pp = (sw & SP_U) ? ((sw & SP_W) ? 2 : 3) : ((sw & SP_W) ? 0 : 3);
    uint32_t wimg = (sw & SP_NC) ? 0x28 : 0x10;        /* I|G, or coherent */
    uint32_t word1 = (sw & ~0xfffu) | 0x100 | wimg | pp;   /* R set */
    volatile uint32_t *g = 0;
    uint32_t word0 = 0;

    htab_remove(vsid, va);
    for (int sec = 0; sec < 2 && !g; sec++) {
        volatile uint32_t *c = group(sec ? ~h : h);

        for (int i = 0; i < 8; i++)
            if (!(c[i * 2] & 0x80000000u)) {
                g = c + i * 2;
                word0 = pte_word0(vsid, va, sec);
                break;
            }
    }
    if (!g) {                  /* both groups full: evict. The software table
                                * still has the victim, it just faults back in. */
        g = group(h) + (victim++ & 7) * 2;
        g[0] = 0;
        word0 = pte_word0(vsid, va, 0);
    }
    g[1] = word1;
    __asm__ volatile("eieio" ::: "memory");
    g[0] = word0;
    __asm__ volatile("sync; isync" ::: "memory");
}

/* Remove every entry of one context, whatever segment it is in. */
static void htab_scrub_ctx(uint32_t ctx)
{
    for (uint32_t i = 0; i < nptegs * 8; i++) {
        uint32_t w0 = htab[i * 2];

        if ((w0 & 0x80000000u) && ((w0 >> 7) & 0xffffff) / 16 == ctx)
            htab[i * 2] = 0;
    }
    __asm__ volatile("sync" ::: "memory");
    tlb_flush_all();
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

static uint32_t *slot(struct aspace *as, uint32_t va, int create)
{
    uint32_t d = as->pgdir[va >> 22];

    if (!(d & SP_P)) {
        if (!create)
            return 0;
        uint32_t p = pmm_alloc(1);

        if (!p)
            return 0;
        zero_page(phys_to_virt(p));
        as->pgdir[va >> 22] = d = p | SP_P;
    }
    return (uint32_t *)phys_to_virt(d & ~0xfffu) + (va >> 12 & 1023);
}

/* Give back the second-level table of va's 4 MB block if nothing is in it. */
static void release_table(struct aspace *as, uint32_t va)
{
    uint32_t d = as->pgdir[va >> 22];
    uint32_t *t;

    if (!(d & SP_P))
        return;
    t = phys_to_virt(d & ~0xfffu);
    for (int i = 0; i < 1024; i++)
        if (t[i])
            return;
    as->pgdir[va >> 22] = 0;
    pmm_free(d & ~0xfffu, 1);
}

static int range_ok(const struct aspace *as, uint32_t va, uint32_t pages)
{
    return as->pgdir && !(va & 0xfff) && pages && va >= as->lo && va < as->hi &&
           pages <= (as->hi - va) / PAGE_SIZE;
}

/* ---- address spaces -------------------------------------------------- */

int aspace_map(struct aspace *as, uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot)
{
    uint32_t done = 0, flags = prot & (SP_W | SP_NC);

    if (as->ctx)
        flags |= SP_U;                       /* every page of a user space */
    else if (prot & SP_U)
        return -1;                           /* the kernel space has no user pages */
    if (!range_ok(as, va, pages) || (pa & 0xfff))
        return -1;
    for (; done < pages; done++) {
        uint32_t *s = slot(as, va + done * PAGE_SIZE, 1);

        if (!s || *s)
            break;                           /* no memory, or already mapped */
        *s = (pa + done * PAGE_SIZE) | SP_P | flags;
    }
    if (done == pages)
        return 0;
    if (done)
        aspace_unmap(as, va, done);          /* undo */
    return -1;
}

int aspace_unmap(struct aspace *as, uint32_t va, uint32_t pages)
{
    int bad = 0;

    if (!range_ok(as, va, pages))
        return -1;
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t a = va + i * PAGE_SIZE, *s = slot(as, a, 0);

        if (!s || !*s) {
            bad = -1;
            continue;
        }
        *s = 0;
        htab_remove(vsid_of(as, a), a);
    }
    for (uint32_t b = va >> 22; b <= (va + (pages - 1) * PAGE_SIZE) >> 22; b++)
        release_table(as, b << 22);
    return bad;
}

int aspace_protect(struct aspace *as, uint32_t va, uint32_t pages, uint32_t prot)
{
    int bad = 0;

    if (!range_ok(as, va, pages))
        return -1;
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t a = va + i * PAGE_SIZE, *s = slot(as, a, 0);

        if (!s || !*s) {
            bad = -1;
            continue;
        }
        *s = (*s & ~(uint32_t)(SP_W | SP_NC)) | (prot & (SP_W | SP_NC));
        htab_remove(vsid_of(as, a), a);      /* refilled with the new rights */
    }
    return bad;
}

uint32_t aspace_resolve(struct aspace *as, uint32_t va)
{
    uint32_t *s;

    if (!as->pgdir || va < as->lo || va >= as->hi)
        return 0;
    s = slot(as, va & ~0xfffu, 0);
    return s && *s ? (*s & ~0xfffu) | (va & 0xfff) : 0;
}

uint32_t aspace_access(struct aspace *as, uint32_t va, int write)
{
    uint32_t *s;

    if (!as->pgdir || va < as->lo || va >= as->hi)
        return 0;
    s = slot(as, va & ~0xfffu, 0);
    if (!s || !(*s & SP_P) || (write && !(*s & SP_W)))
        return 0;
    return (*s & ~0xfffu) | (va & 0xfff);
}

struct aspace *aspace_create(void)
{
    struct aspace *as;
    uint32_t dir;

    if (!kas.pgdir || next_ctx >= MAX_CTX)
        return 0;
    as = kmalloc(sizeof *as);
    dir = pmm_alloc(1);
    if (!as || !dir) {
        if (as)
            kfree(as);
        if (dir)
            pmm_free(dir, 1);
        return 0;
    }
    zero_page(phys_to_virt(dir));
    as->pgdir = phys_to_virt(dir);
    as->dir_phys = dir;
    as->ctx = next_ctx++;                    /* never reused */
    as->lo = USER_BASE;
    as->hi = USER_END;
    return as;
}

void aspace_destroy(struct aspace *as)
{
    if (!as || as == &kas)
        return;
    if (cur == as)
        aspace_activate(0);
    htab_scrub_ctx(as->ctx);                 /* nothing can reach the pages now */
    for (uint32_t d = 0; d < 1024; d++) {
        uint32_t e = as->pgdir[d];
        uint32_t *t;

        if (!(e & SP_P))
            continue;
        t = phys_to_virt(e & ~0xfffu);
        for (int i = 0; i < 1024; i++)
            if (t[i] & SP_P)
                pmm_free(t[i] & ~0xfffu, 1);
        pmm_free(e & ~0xfffu, 1);
    }
    pmm_free(as->dir_phys, 1);
    kfree(as);
}

/* Load segment registers 0-11. Kernel segments 12-15 never change. The TLB is
 * tagged with VSIDs, so nothing needs flushing here. */
void aspace_activate(struct aspace *as)
{
    uint32_t ctx = as ? as->ctx : 0;

    for (uint32_t s = 0; s < USER_SEGS; s++)
        __asm__ volatile("mtsrin %0, %1" :: "r"(SR_KP | (ctx * 16 + s)), "r"(s << 28));
    __asm__ volatile("sync; isync" ::: "memory");
    cur = as ? as : &kas;
}

/* ---- the kernel's own space (old interface) -------------------------- */

int vm_map(uint32_t va, uint32_t pa, uint32_t pages, uint32_t prot)
{
    return aspace_map(&kas, va, pa, pages, prot);
}

int vm_unmap(uint32_t va, uint32_t pages) { return aspace_unmap(&kas, va, pages); }

int vm_protect(uint32_t va, uint32_t pages, uint32_t prot)
{
    return aspace_protect(&kas, va, pages, prot);
}

uint32_t vm_resolve(uint32_t va) { return aspace_resolve(&kas, va); }

int vm_fault(uint32_t addr, int write, int fetch)
{
    struct aspace *as = addr < USER_END ? cur : &kas;

    (void)fetch;                             /* no page-level execute rights yet */
    if (!as->pgdir || addr < as->lo || addr >= as->hi)
        return 0;
    for (int tries = 0; tries < 2; tries++) {
        uint32_t page = addr & ~0xfffu, *s = slot(as, page, 0);
        uint32_t sw = s ? *s : 0;

        if ((sw & SP_P) && (!write || (sw & SP_W))) {
            htab_insert(vsid_of(as, page), page, sw);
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
    kas.pgdir = phys_to_virt(dir);
    kas.dir_phys = dir;
    zero_page(kas.pgdir);
    __asm__ volatile("sync; mtsdr1 %0; isync" :: "r"(pa | (HTAB_BYTES / 65536 - 1)));
    tlb_flush_all();                                     /* drop stale translations */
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

void vm_selftest(void)
{
    uint32_t free0 = pmm_free_pages(), used0 = vm_htab_used(), pa[8] = { 0 };
    volatile uint32_t *v = (volatile uint32_t *)VM_BASE;
    const char *test_name = "vm self-test";
    int bad = 0;

    if (!kas.pgdir) {
        printk("vm self-test: skipped (no page tables)\n");
        return;
    }
    for (int i = 0; i < 8; i++) {
        pa[i] = pmm_alloc(1);
        FAIL_IF(!pa[i]);
    }
    if (bad) {
        printk("vm self-test: FAILED (out of memory)\n");
        return;
    }

    /* scattered physical pages behind consecutive virtual ones */
    for (int i = 0; i < 8; i++)
        FAIL_IF(vm_map(VM_BASE + i * PAGE_SIZE, pa[i], 1, VM_WRITE) != 0);
    FAIL_IF(vm_map(VM_BASE, pa[1], 1, VM_WRITE) != -1);        /* double map refused */
    for (int i = 0; i < 8; i++)
        v[i * 1024] = 0x1000 + i;                            /* DSI, fill, retry */
    for (int i = 0; i < 8; i++)
        FAIL_IF(*(volatile uint32_t *)phys_to_virt(pa[i]) != 0x1000u + i);
    for (int i = 0; i < 8; i++)
        FAIL_IF(vm_resolve(VM_BASE + i * PAGE_SIZE + 12) != pa[i] + 12);
    FAIL_IF(vm_resolve(VM_BASE + 0x200000) != 0);

    /* read-only: reads work, a write faults, the hook unprotects, it retries */
    vm_fault_hook = test_hook;
    hook_calls = 0;
    FAIL_IF(vm_protect(VM_BASE + 0x1000, 1, 0) != 0);
    FAIL_IF(v[1024] != 0x1001);
    FAIL_IF(hook_calls != 0);
    v[1024] = 0xbeef;
    FAIL_IF(hook_calls != 1);
    FAIL_IF(*(volatile uint32_t *)phys_to_virt(pa[1]) != 0xbeef);

    /* an unmapped page: the hook maps it on the first touch */
    FAIL_IF(v[0x100000 / 4] != 0);
    FAIL_IF(hook_calls != 2);
    uint32_t demand = vm_resolve(VM_BASE + 0x100000);

    FAIL_IF(!demand);
    vm_fault_hook = 0;

    /* take it all down again; nothing may be left behind */
    FAIL_IF(vm_unmap(VM_BASE, 8) != 0);
    FAIL_IF(vm_unmap(VM_BASE + 0x100000, 1) != 0);
    FAIL_IF(vm_unmap(VM_BASE, 1) != -1);                       /* already gone */
    FAIL_IF(vm_resolve(VM_BASE) != 0);
    for (int i = 0; i < 8; i++)
        FAIL_IF(pmm_free(pa[i], 1) != 0);
    FAIL_IF(demand && pmm_free(demand, 1) != 0);
    FAIL_IF(pmm_free_pages() != free0);
    FAIL_IF(vm_htab_used() != used0);
    printk("vm self-test: %s\n", bad ? "FAILED" : "ok");
}

/* The hashed entry for (vsid, va): its second word, or 0 if there is none. */
static uint32_t htab_word1(uint32_t vsid, uint32_t va)
{
    uint32_t h = hash_of(vsid, va);

    for (int sec = 0; sec < 2; sec++) {
        volatile uint32_t *g = group(sec ? ~h : h);

        for (int i = 0; i < 8; i++)
            if (g[i * 2] == pte_word0(vsid, va, sec))
                return g[i * 2 + 1];
    }
    return 0;
}

#define PP(w) ((w) & 3u)

uint32_t vm_htab_lookup(struct aspace *as, uint32_t va)
{
    return htab_word1(vsid_of(as, va), va);
}

uint32_t vm_htab_count_ctx(uint32_t ctx)
{
    uint32_t n = 0;

    for (uint32_t i = 0; i < nptegs * 8; i++) {
        uint32_t w0 = htab[i * 2];

        n += (w0 >> 31) && ((w0 >> 7) & 0xffffff) / 16 == ctx;
    }
    return n;
}

void aspace_selftest(void)
{
    uint32_t free0 = pmm_free_pages(), used0 = vm_htab_used();
    uint32_t pa1 = pmm_alloc(1), pa2 = pmm_alloc(1), pa3 = pmm_alloc(1), kpa = pmm_alloc(1);
    volatile uint32_t *u = (volatile uint32_t *)0x10000000u;
    volatile uint32_t *kv = (volatile uint32_t *)(VM_BASE + 0x200000);
    struct aspace *a, *b;
    uint32_t ca, cb, w;
    const char *test_name = "aspace self-test";
    int bad = 0;

    if (!kas.pgdir) {
        printk("aspace self-test: skipped (no page tables)\n");
        return;
    }
    a = aspace_create();
    b = aspace_create();
    if (!pa1 || !pa2 || !pa3 || !kpa || !a || !b) {
        printk("aspace self-test: FAILED (out of memory)\n");
        aspace_destroy(a);
        aspace_destroy(b);
        for (uint32_t p = 0; p < 4; p++) {
            uint32_t q = p == 0 ? pa1 : p == 1 ? pa2 : p == 2 ? pa3 : kpa;

            if (q)
                pmm_free(q, 1);
        }
        return;
    }
    ca = a->ctx;
    cb = b->ctx;
    FAIL_IF(!ca || !cb || ca == cb);
    *(volatile uint32_t *)phys_to_virt(pa1) = 0x11111111;
    *(volatile uint32_t *)phys_to_virt(pa2) = 0x22222222;
    *(volatile uint32_t *)phys_to_virt(pa3) = 0x33333333;

    /* limits: not below 64 KB, not into the kernel, not across the end, and no
     * user pages in the kernel space */
    FAIL_IF(aspace_map(a, 0x1000, pa1, 1, VM_WRITE) != -1);
    FAIL_IF(aspace_map(a, USER_END, pa1, 1, VM_WRITE) != -1);
    FAIL_IF(aspace_map(a, USER_END - PAGE_SIZE, pa1, 2, VM_WRITE) != -1);
    FAIL_IF(vm_map(VM_BASE + 0x300000, pa1, 1, VM_WRITE | VM_USER) != -1);

    /* the same address, two different pages */
    FAIL_IF(aspace_map(a, 0x10000000, pa1, 1, VM_WRITE) != 0);
    FAIL_IF(aspace_map(b, 0x10000000, pa2, 1, VM_WRITE) != 0);
    FAIL_IF(aspace_map(a, 0x10001000, pa3, 1, 0) != 0);        /* read-only */
    FAIL_IF(aspace_resolve(a, 0x10000010) != pa1 + 0x10);
    FAIL_IF(aspace_resolve(b, 0x10000010) != pa2 + 0x10);
    FAIL_IF(aspace_resolve(a, 0x10002000) != 0);
    FAIL_IF(aspace_resolve(b, 0x10001000) != 0);

    aspace_activate(a);
    FAIL_IF(aspace_current() != a);
    FAIL_IF(u[0] != 0x11111111);                               /* DSI, fill from a's table */
    FAIL_IF(u[1024] != 0x33333333);
    w = htab_word1(a->ctx * 16 + 1, 0x10000000);
    FAIL_IF(!w || PP(w) != 2);                                 /* user rw */
    w = htab_word1(a->ctx * 16 + 1, 0x10001000);
    FAIL_IF(!w || PP(w) != 3);                                 /* user read-only */

    aspace_activate(b);
    FAIL_IF(u[0] != 0x22222222);
    u[0] = 0x22220001;
    FAIL_IF(*(volatile uint32_t *)phys_to_virt(pa2) != 0x22220001);
    FAIL_IF(*(volatile uint32_t *)phys_to_virt(pa1) != 0x11111111);   /* a is untouched */
    FAIL_IF(vm_fault(0x10001000, 0, 0) != 0);                  /* b has nothing there */
    aspace_activate(a);
    FAIL_IF(u[0] != 0x11111111);
    FAIL_IF(vm_fault(0x10001000, 0, 0) != 1);
    FAIL_IF(vm_fault(0x10001000, 1, 0) != 0);                  /* a write to read-only */

    /* protect: refilled with the new rights */
    FAIL_IF(aspace_protect(a, 0x10001000, 1, VM_WRITE) != 0);
    FAIL_IF(htab_word1(a->ctx * 16 + 1, 0x10001000) != 0);     /* old entry is gone */
    u[1024] = 0x33330001;
    FAIL_IF(*(volatile uint32_t *)phys_to_virt(pa3) != 0x33330001);
    w = htab_word1(a->ctx * 16 + 1, 0x10001000);
    FAIL_IF(!w || PP(w) != 2);

    /* kernel pages are 00 (rw) and 11 (read-only), never 10 */
    FAIL_IF(vm_map(VM_BASE + 0x200000, kpa, 1, VM_WRITE) != 0);
    *kv = 1;
    w = htab_word1(15, VM_BASE + 0x200000);
    FAIL_IF(!w || PP(w) != 0);
    FAIL_IF(vm_protect(VM_BASE + 0x200000, 1, 0) != 0);
    FAIL_IF(*kv != 1);
    w = htab_word1(15, VM_BASE + 0x200000);
    FAIL_IF(!w || PP(w) != 3);
    FAIL_IF(vm_unmap(VM_BASE + 0x200000, 1) != 0);
    FAIL_IF(pmm_free(kpa, 1) != 0);

    /* destroy gives back every frame (a's two, b's one) and the hashed entries,
     * also for a space that is still active */
    FAIL_IF(!vm_htab_count_ctx(ca) || !vm_htab_count_ctx(cb));
    aspace_activate(0);
    aspace_destroy(a);
    aspace_activate(b);
    aspace_destroy(b);
    FAIL_IF(aspace_current() != aspace_kernel());
    FAIL_IF(vm_htab_count_ctx(ca) || vm_htab_count_ctx(cb));
    FAIL_IF(pmm_free_pages() != free0);
    FAIL_IF(vm_htab_used() != used0);
    printk("aspace self-test: %s\n", bad ? "FAILED" : "ok");
}
