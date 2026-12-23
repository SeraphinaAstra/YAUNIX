/* Randomised checks. Three parts, all against a model that is simple enough to
 * be obviously right:
 *   1. two user spaces, random map/unmap/protect/resolve/fault/uaccess, compared
 *      with a shadow table (and the hashed page table swept for coherence);
 *   2. the system call entry with random registers: right result, right errno,
 *      nothing else touched;
 *   3. random machine code in user mode: whatever it does, the kernel's own
 *      state afterwards must be exactly what it was before.
 * See docs/FUZZ.md. */
#include <stdint.h>
#include <yaunix/errno.h>
#include <yaunix/syscall.h>
#include "fuzz.h"
#include "kheap.h"
#include "layout.h"
#include "pmm.h"
#include "printk.h"
#include "proc.h"
#include "string.h"
#include "trap.h"
#include "uaccess.h"
#include "vm.h"

extern void syscall_dispatch(struct trapframe *tf);
extern char _start[], _etext[];

#define NPG  64
#define WIN  0x103f0000u            /* 64 pages, crossing the 4 MB boundary at 0x10400000 */
#define WINP (WIN >> 12)
#define CR0_SO 0x10000000u

static uint32_t rs = 1;
static int nfail;

#define FZ(c) do { if (c) { if (nfail++ < 10) printk("fuzz: line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

/* ---- part 1: address spaces against a shadow table ------------------- */

struct model {
    struct aspace *as;
    uint32_t pa[NPG], sig[NPG];     /* frame of each page, and the word kept at its start */
    uint8_t rt[NPG];                /* 0 none, 1 read-only, 2 writable */
};

static struct model M[2];
static uint8_t bufa[40001], bufb[40001];
static struct proc fake;

static uint32_t *frame(uint32_t pa) { return phys_to_virt(pa); }

static void set_proc(struct aspace *as)
{
    memset(&fake, 0, sizeof fake);
    fake.as = as;
    current_proc = as ? &fake : 0;
}

static void free_run(uint32_t pa, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        FZ(pmm_free(pa + i * PAGE_SIZE, 1) != 0);
}

static void op_map(struct model *m, uint32_t i, uint32_t n)
{
    int vacant = 1, r;
    uint32_t pa, prot = (rnd() & 1) ? VM_WRITE : 0;

    for (uint32_t j = 0; j < n; j++)
        if (m->rt[i + j])
            vacant = 0;
    pa = pmm_alloc(n);
    if (!pa)
        return;
    r = aspace_map(m->as, WIN + i * PAGE_SIZE, pa, n, prot);
    if (vacant && !r) {
        for (uint32_t j = 0; j < n; j++) {
            m->pa[i + j] = pa + j * PAGE_SIZE;
            m->rt[i + j] = prot ? 2 : 1;
            m->sig[i + j] = frame(m->pa[i + j])[0] = rnd();
        }
        return;
    }
    FZ(vacant);                     /* a free range must map */
    FZ(!vacant && !r);              /* an occupied one must not */
    free_run(pa, n);
}

static void op_unmap(struct model *m, uint32_t i, uint32_t n)
{
    int absent = 0, r;

    for (uint32_t j = 0; j < n; j++)
        absent |= !m->rt[i + j];
    r = aspace_unmap(m->as, WIN + i * PAGE_SIZE, n);
    FZ((r != 0) != absent);
    for (uint32_t j = 0; j < n; j++)
        if (m->rt[i + j]) {          /* unmapping does not free: the caller does */
            m->rt[i + j] = 0;
            free_run(m->pa[i + j], 1);
        }
}

static void op_protect(struct model *m, uint32_t i, uint32_t n)
{
    int absent = 0, r;
    uint32_t prot = (rnd() & 1) ? VM_WRITE : 0;

    for (uint32_t j = 0; j < n; j++)
        absent |= !m->rt[i + j];
    r = aspace_protect(m->as, WIN + i * PAGE_SIZE, n, prot);
    FZ((r != 0) != absent);
    for (uint32_t j = 0; j < n; j++)
        if (m->rt[i + j])
            m->rt[i + j] = prot ? 2 : 1;
}

static void op_resolve(struct model *m, uint32_t i)
{
    uint32_t off = rnd() & 0xfff, va = WIN + i * PAGE_SIZE + off;
    uint32_t want = m->rt[i] ? m->pa[i] | off : 0;

    FZ(aspace_resolve(m->as, va) != want);
    FZ(aspace_access(m->as, va, 0) != (m->rt[i] >= 1 ? want : 0));
    FZ(aspace_access(m->as, va, 1) != (m->rt[i] >= 2 ? want : 0));
}

/* The kernel reads and writes through the user addresses: this is what shows
 * that two spaces with the same address do not see each other's pages. */
static void op_touch(struct model *m, uint32_t i)
{
    volatile uint32_t *p = (volatile uint32_t *)(WIN + i * PAGE_SIZE);

    if (!m->rt[i])
        return;
    aspace_activate(m->as);
    FZ(*p != m->sig[i]);
    if (m->rt[i] == 2) {
        m->sig[i] = rnd();
        *p = m->sig[i];
        FZ(frame(m->pa[i])[0] != m->sig[i]);
    }
}

static void op_fault(struct model *m, uint32_t i)
{
    int w = rnd() & 1, got;
    int want = m->rt[i] && (!w || m->rt[i] == 2);

    aspace_activate(m->as);
    got = vm_fault(WIN + i * PAGE_SIZE + (rnd() & 0xffc), w, 0);
    FZ((got != 0) != want);
}

/* Is every page of [a, a+len) in the window with at least these rights? */
static int mexp(const struct model *m, uint32_t a, uint32_t len, int write)
{
    uint32_t end = a + len - 1;

    if (end < a)
        return 0;
    for (uint32_t p = a >> 12; p <= end >> 12; p++) {
        if (p < WINP || p >= WINP + NPG || m->rt[p - WINP] < (write ? 2 : 1))
            return 0;
        if (p == 0xfffff)
            break;
    }
    return 1;
}

static uint32_t msum(const struct model *m, uint32_t a, uint32_t len)
{
    uint32_t s = 0;

    for (uint32_t x = a; len--; x++) {
        uint32_t idx = (x >> 12) - WINP;

        if (idx < NPG && m->rt[idx])
            s = s * 31 + ((uint8_t *)phys_to_virt(m->pa[idx]))[x & 0xfff];
    }
    return s;
}

static void op_uaccess(struct model *m)
{
    uint32_t a = WIN - PAGE_SIZE + rnd() % (NPG * PAGE_SIZE + 2 * PAGE_SIZE);
    uint32_t len = 1 + (rnd() % 3 == 0 ? rnd() % 40000 : rnd() % 200);
    int write = rnd() & 1, want, r;

    if (rnd() & 1) {                 /* ranges that start or end right at a page boundary */
        uint32_t b = WIN + (rnd() % (NPG + 2)) * PAGE_SIZE - PAGE_SIZE;

        a = b - rnd() % 8;
        len = 1 + rnd() % 16 + (rnd() & 1 ? PAGE_SIZE * (rnd() % 4) : 0);
        if (rnd() % 3 == 0)          /* the last byte is the first byte of a page */
            len = (b - a) + 1 + PAGE_SIZE * (rnd() % 3);
    }
    want = mexp(m, a, len, write);
    set_proc(m->as);
    FZ((user_range_ok(a, len, write) == 0) != want);
    if (write) {
        uint32_t before = msum(m, a, len), seed = rnd();

        for (uint32_t k = 0; k < len; k++)
            bufa[k] = seed + k * 7;
        r = copy_to_user(a, bufa, len);
        FZ(r != (want ? 0 : -EFAULT));
        if (want) {
            for (uint32_t k = 0; k < len; k++) {
                uint32_t x = a + k, idx = (x >> 12) - WINP;

                FZ(((uint8_t *)phys_to_virt(m->pa[idx]))[x & 0xfff] != bufa[k]);
            }
            for (uint32_t p = a >> 12; p <= (a + len - 1) >> 12; p++)
                m->sig[p - WINP] = frame(m->pa[p - WINP])[0];
        } else {
            FZ(msum(m, a, len) != before);       /* a failed copy leaves no trace */
        }
    } else {
        r = copy_from_user(bufb, a, len);
        FZ(r != (want ? 0 : -EFAULT));
        for (uint32_t k = 0; want && k < len; k++) {
            uint32_t x = a + k, idx = (x >> 12) - WINP;

            FZ(((uint8_t *)phys_to_virt(m->pa[idx]))[x & 0xfff] != bufb[k]);
        }
    }
    set_proc(0);
}

/* Addresses that must never be accepted, whatever the rights. */
static void wild_uaccess(struct model *m)
{
    static const uint32_t wild[][2] = {
        { 0, 1 }, { 0xffffffffu, 1 }, { 0xfffffff0u, 0x20 }, { USER_END - 1, 2 },
        { USER_END, 1 }, { USER_BASE - 1, 1 }, { 0xc0000000u, 4 }, { 0xf0000000u, 16 },
        { 0x80080000u, 16 }, { 0x9c008000u, 16 }, { USER_BASE - 8, 8 }, { WIN, 0xffffffffu },
    };

    set_proc(m->as);
    for (unsigned k = 0; k < sizeof wild / sizeof wild[0]; k++)
        for (int w = 0; w < 2; w++) {
            FZ(user_range_ok(wild[k][0], wild[k][1], w) == 0);
            if (wild[k][1] <= 32) {
                FZ(copy_to_user(wild[k][0], bufa, wild[k][1]) == 0);
                FZ(copy_from_user(bufb, wild[k][0], wild[k][1]) == 0);
            }
        }
    set_proc(0);
}

/* The hashed table may hold less than the software table says, never more. */
static void sweep(void)
{
    for (int k = 0; k < 2; k++)
        for (uint32_t i = 0; i < NPG; i++) {
            struct model *m = &M[k];
            uint32_t w = vm_htab_lookup(m->as, WIN + i * PAGE_SIZE);

            if (!m->rt[i]) {
                FZ(w != 0);
            } else if (w) {
                FZ((w & ~0xfffu) != m->pa[i]);
                FZ((w & 3) != (m->rt[i] == 2 ? 2u : 3u));
            }
        }
}

static void part_model(uint32_t iters)
{
    wild_uaccess(&M[0]);
    for (uint32_t it = 0; it < iters; it++) {
        struct model *m = &M[rnd() & 1];
        uint32_t i = rnd() % NPG, n = (rnd() & 1) ? 1 : 1 + rnd() % 6;

        if (n > NPG - i)
            n = NPG - i;
        switch (rnd() % 10) {
        case 0: case 1: case 2: op_map(m, i, n); break;
        case 3: case 4:         op_unmap(m, i, n); break;
        case 5:                 op_protect(m, i, n); break;
        case 6:                 (rnd() & 1) ? op_resolve(m, i) : op_uaccess(m); break;
        case 7:                 op_touch(m, i); break;
        case 8:                 op_fault(m, i); break;
        default:                op_uaccess(m); break;
        }
        if (!(it & 15))
            sweep();
    }
    sweep();
    aspace_activate(0);
}

/* ---- part 2: the system call entry ----------------------------------- */

static void part_syscalls(uint32_t iters)
{
    struct trapframe tf, was;

    set_proc(M[0].as);
    for (uint32_t k = 0; k < iters; k++) {
        uint32_t want = 0, *w = (uint32_t *)&tf;

        for (unsigned i = 0; i < sizeof tf / 4; i++)
            w[i] = rnd();
        tf.cr &= ~CR0_SO;
        switch (rnd() % 5) {
        case 0:                                   /* unknown number */
            tf.gpr[0] = (rnd() & 1) ? 5 + rnd() % 100 : (rnd() | 8);
            want = ENOSYS;
            break;
        case 1:                                   /* read: fd 0 is the keyboard */
            tf.gpr[0] = SYS_read;
            if (rnd() % 3) {
                tf.gpr[3] = 1 + rnd() % 7;
                want = EBADF;
            } else if (rnd() & 1) {
                tf.gpr[3] = 0;
                tf.gpr[5] = 0;                    /* nothing to read: succeeds */
            } else {
                tf.gpr[3] = 0;                    /* bad buffer, so it cannot block */
                tf.gpr[4] = USER_END + rnd() % 0x10000;
                tf.gpr[5] = 1 + rnd() % 100;
                want = EFAULT;
            }
            break;
        case 2:                                   /* write to something that is not the screen */
            tf.gpr[0] = SYS_write;
            tf.gpr[3] = (rnd() & 1) ? 3 + rnd() % 5 : 0;
            want = EBADF;
            break;
        case 3:                                   /* write to the screen from a bad buffer */
            tf.gpr[0] = SYS_write;
            tf.gpr[3] = 1 + (rnd() & 1);
            tf.gpr[4] = (rnd() & 1) ? USER_END + rnd() % 0x10000 : 0xfffffff0u;
            tf.gpr[5] = 1 + rnd() % 100;
            want = EFAULT;
            break;
        default:                                  /* a huge length */
            tf.gpr[0] = SYS_write;
            tf.gpr[3] = 1 + (rnd() & 1);
            tf.gpr[5] = 0x80000000u | rnd();
            want = EFAULT;
            break;
        }
        was = tf;
        syscall_dispatch(&tf);
        FZ(tf.gpr[3] != want);
        FZ(!!(tf.cr & CR0_SO) != !!want);
        FZ((tf.cr & ~CR0_SO) != (was.cr & ~CR0_SO));
        for (int i = 0; i < 32; i++)
            FZ(i != 3 && tf.gpr[i] != was.gpr[i]);
        FZ(tf.srr0 != was.srr0 || tf.srr1 != was.srr1 || tf.lr != was.lr || tf.ctr != was.ctr ||
           tf.xer != was.xer || tf.dar != was.dar || tf.dsisr != was.dsisr || tf.vec != was.vec);
    }
    set_proc(0);
}

/* ---- part 3: random programs ------------------------------------------ */

#define CODE 0x10000000u

struct inv {
    uint32_t sdr1, sprg0, msr, sr[4], bat[16], vectors, text;
};

static uint32_t csum(const void *p, uint32_t bytes)
{
    const uint32_t *w = p;
    uint32_t s = 0x1234567;

    for (bytes /= 4; bytes--; w++)
        s = (s << 5 | s >> 27) ^ *w;
    return s;
}

#define MFSPR(v, n) __asm__ volatile("mfspr %0," #n : "=r"(v))
#define MFSR(v, n)  __asm__ volatile("mfsr %0," #n : "=r"(v))

/* Everything that user mode must never be able to change. */
static void snap(struct inv *v)
{
    uint32_t *b = v->bat;

    MFSPR(v->sdr1, 25);
    MFSPR(v->sprg0, 272);
    __asm__ volatile("mfmsr %0" : "=r"(v->msr));
    MFSR(v->sr[0], 12); MFSR(v->sr[1], 13); MFSR(v->sr[2], 14); MFSR(v->sr[3], 15);
    MFSPR(b[0], 528); MFSPR(b[1], 529); MFSPR(b[2], 530); MFSPR(b[3], 531);
    MFSPR(b[4], 532); MFSPR(b[5], 533); MFSPR(b[6], 534); MFSPR(b[7], 535);
    MFSPR(b[8], 536); MFSPR(b[9], 537); MFSPR(b[10], 538); MFSPR(b[11], 539);
    MFSPR(b[12], 540); MFSPR(b[13], 541); MFSPR(b[14], 542); MFSPR(b[15], 543);
    v->vectors = csum(phys_to_virt(0), 0x2000);
    v->text = csum(_start, (uint32_t)(_etext - _start) & ~3u);
}

static uint32_t pointer(void)
{
    switch (rnd() % 10) {
    case 0: return CODE + rnd() % 0x3000;
    case 1: return (CODE + rnd() % 0x3000) & ~3u;
    case 2: return 0xc0000000u + rnd() % 0x1000000;       /* kernel RAM */
    case 3: return 0xf0000000u + rnd() % 0x8000000;       /* kernel vm */
    case 4: return 0x80080000u + rnd() % 0x10000;         /* USB, under a BAT */
    case 5: return 0x9c000000u + rnd() % 0x100000;        /* framebuffer, under a BAT */
    case 6: return USER_STACK_TOP - rnd() % 0x10000;
    case 7: return rnd() & 1 ? 0 : 0xffffffffu;
    case 8: return 0xbfffffffu;
    default: return rnd();
    }
}

static void part_programs(uint32_t iters)
{
    static uint32_t code[PAGE_SIZE / 4], zeros[PAGE_SIZE / 4];
    struct inv before, after;
    int base = nfail;
    uint32_t free0 = pmm_free_pages(), exited = 0, dsi = 0, isi = 0, prog = 0, fp = 0, other = 0;

    snap(&before);
    proc_verbose = 0;
    for (uint32_t it = 0; it < iters; it++) {
        struct trapframe regs;
        struct proc *p = proc_create();
        uint32_t ctx, *w = (uint32_t *)&after;
        int status;

        for (unsigned i = 0; i < PAGE_SIZE / 4; i++) {
            uint32_t x;

            do
                x = rnd();
            while ((x >> 26) >= 16 && (x >> 26) <= 19);   /* no branch, sc or rfi: it runs straight on */
            code[i] = x;
        }
        if (!p || proc_map_bytes(p, CODE, code, sizeof code, VM_WRITE) ||
            proc_map_bytes(p, CODE + 0x1000, zeros, sizeof zeros, VM_WRITE) ||
            proc_map_bytes(p, CODE + 0x2000, zeros, sizeof zeros, 0)) {
            printk("fuzz: out of memory in part 3\n");
            proc_destroy(p);
            break;
        }
        memset(&regs, 0, sizeof regs);
        for (int i = 2; i < 32; i++)
            regs.gpr[i] = pointer();
        regs.gpr[0] = pointer();
        regs.cr = rnd(); regs.xer = rnd(); regs.ctr = pointer(); regs.lr = pointer();
        ctx = p->as->ctx;
        status = proc_enter_regs(p, CODE, USER_STACK_TOP - 16, &regs);
        proc_destroy(p);
        if (status >= 0 && status < 0x80) exited++;
        else if (status == 0x83) dsi++;
        else if (status == 0x84) isi++;
        else if (status == 0x87) prog++;
        else if (status == 0x88) fp++;
        else other++;

        snap(&after);
        for (unsigned i = 0; i < sizeof after / 4; i++)
            FZ(w[i] != ((uint32_t *)&before)[i]);
        FZ(current_proc != 0 || exc_depth != 0);
        FZ(aspace_current() != aspace_kernel());
        FZ(pmm_free_pages() != free0);
        FZ(vm_htab_count_ctx(ctx) != 0);
        if (nfail != base)
            break;
    }
    proc_verbose = 1;
    printk("fuzz: programs: %u exit, %u dsi, %u isi, %u illegal, %u fp, %u other\n",
           exited, dsi, isi, prog, fp, other);
}

/* ---------------------------------------------------------------------- */

void fuzz(uint32_t seed, uint32_t scale)
{
    uint32_t free0 = pmm_free_pages(), used0 = vm_htab_used(), ctx[2];

    if (!scale)
        scale = 1;
    rs = seed ? seed : 1;
    nfail = 0;
    memset(M, 0, sizeof M);
    for (int k = 0; k < 2; k++) {
        M[k].as = aspace_create();
        if (!M[k].as) {
            printk("fuzz: FAILED (out of memory)\n");
            aspace_destroy(M[0].as);
            return;
        }
        ctx[k] = M[k].as->ctx;
    }
    part_model(2000 * scale);
    part_syscalls(400 * scale);
    for (int k = 0; k < 2; k++)
        aspace_destroy(M[k].as);               /* frees every page still mapped */
    FZ(vm_htab_count_ctx(ctx[0]) || vm_htab_count_ctx(ctx[1]));
    part_programs(60 * scale);
    FZ(pmm_free_pages() != free0);
    FZ(vm_htab_used() != used0);
    if (nfail)
        printk("fuzz: FAILED (%d failures, seed %u, scale %u)\n", nfail, seed, scale);
    else
        printk("fuzz: ok (seed %u)\n", seed);
}
