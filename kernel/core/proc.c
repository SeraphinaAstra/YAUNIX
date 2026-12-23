/* Processes (M1: one at a time, run to completion). See docs/USER.md. */
#include <stdint.h>
#include "cache.h"
#include "kheap.h"
#include "layout.h"
#include "panic.h"
#include "pmm.h"
#include "printk.h"
#include "proc.h"
#include "selftest.h"
#include "string.h"
#include "trap.h"

struct proc *current_proc;

/* Map `pages` zeroed pages at va, all or nothing. The space owns the frames. */
static int map_zero_pages(struct aspace *as, uint32_t va, uint32_t pages, uint32_t prot)
{
    uint32_t i;

    for (i = 0; i < pages; i++) {
        uint32_t pa = pmm_alloc(1);

        if (!pa)
            break;
        memset(phys_to_virt(pa), 0, PAGE_SIZE);
        if (aspace_map(as, va + i * PAGE_SIZE, pa, 1, prot)) {
            pmm_free(pa, 1);
            break;
        }
    }
    if (i == pages)
        return 0;
    while (i--) {                                    /* undo what this call mapped */
        uint32_t a = va + i * PAGE_SIZE, pa = aspace_resolve(as, a);

        aspace_unmap(as, a, 1);
        pmm_free(pa, 1);
    }
    return -1;
}

struct proc *proc_create(void)
{
    static int next_pid = 1;
    struct proc *p = kmalloc(sizeof *p);

    if (!p)
        return 0;
    memset(p, 0, sizeof *p);
    p->as = aspace_create();
    if (!p->as || map_zero_pages(p->as, USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE,
                                 USER_STACK_PAGES, VM_WRITE)) {
        proc_destroy(p);
        return 0;
    }
    p->pid = next_pid++;
    return p;
}

void proc_destroy(struct proc *p)
{
    if (!p)
        return;
    if (p->as)
        aspace_destroy(p->as);
    kfree(p);
}

int proc_map_bytes(struct proc *p, uint32_t va, const void *src, uint32_t len, uint32_t prot)
{
    uint32_t first = va & ~(PAGE_SIZE - 1), end = va + len, pages;
    const uint8_t *s = src;

    if (!p->as || end < va)
        return -1;
    pages = (end - first + PAGE_SIZE - 1) / PAGE_SIZE;
    if (!pages)
        return 0;
    if (map_zero_pages(p->as, first, pages, prot & VM_WRITE))
        return -1;
    for (uint32_t a = va; a < end;) {
        uint32_t n = PAGE_SIZE - (a & (PAGE_SIZE - 1));
        uint8_t *dst = phys_to_virt(aspace_resolve(p->as, a));

        if (n > end - a)
            n = end - a;
        memcpy(dst, s + (a - va), n);
        icache_sync(dst, n);                         /* it may be code */
        a += n;
    }
    return 0;
}

int proc_verbose = 1;

int proc_enter(struct proc *p, uint32_t entry, uint32_t sp)
{
    return proc_enter_regs(p, entry, sp, 0);
}

int proc_enter_regs(struct proc *p, uint32_t entry, uint32_t sp, const struct trapframe *regs)
{
    int status;

    if (current_proc || !p->as)
        panic("proc_enter: a process is already running, or this one has finished");
    memset(&p->tf, 0, sizeof p->tf);
    if (regs)
        p->tf = *regs;
    p->tf.srr0 = entry;
    p->tf.srr1 = MSR_USER;
    p->tf.gpr[1] = sp & ~15u;
    current_proc = p;
    p->running = 1;
    aspace_activate(p->as);
    status = user_enter(&p->kctx, &p->tf);       /* returns from proc_finish */
    return status;
}

_Noreturn void proc_finish(int status)
{
    struct proc *p = current_proc;

    if (!p)
        panic("proc_finish with no process running");
    exc_depth = 0;                    /* we leave the handler without returning */
    current_proc = 0;
    p->running = 0;
    p->status = status;
    aspace_destroy(p->as);            /* also switches back to the kernel's segments */
    p->as = 0;
    user_leave(&p->kctx, status);
}

_Noreturn void proc_fault(const struct trapframe *tf)
{
    const char *what;
    uint32_t addr = tf->dar;

    switch (tf->vec) {
    case 0x300: what = "bad data access"; break;
    case 0x400: what = "bad instruction fetch"; addr = tf->srr0; break;
    case 0x600: what = "alignment error"; break;
    case 0x700: what = "illegal or privileged instruction"; break;
    case 0x800: what = "floating point not available"; break;
    default:    what = "exception"; break;
    }
    if (proc_verbose)
        printk("process %d killed: %s (vector %x) at pc=%08x addr=%08x\n",
               current_proc ? current_proc->pid : 0, what, tf->vec, tf->srr0, addr);
    proc_finish(0x80 | (tf->vec >> 8));
}

/* ---- self-test ------------------------------------------------------- */

static const uint32_t prog_exit42[] = {
    0x38000001,                      /* li r0, 1       exit */
    0x3860002a,                      /* li r3, 42 */
    0x44000002,                      /* sc */
};
static const uint32_t prog_enosys_errno[] = {
    0x38000063,                      /* li r0, 99      no such call */
    0x44000002,                      /* sc             r3 = ENOSYS, SO set */
    0x38000001,                      /* li r0, 1 */
    0x44000002,                      /* sc             exit(r3) */
};
static const uint32_t prog_enosys_so[] = {
    0x38000063,                      /* li r0, 99 */
    0x44000002,                      /* sc */
    0x7ca00026,                      /* mfcr r5 */
    0x54a327fe,                      /* rlwinm r3, r5, 4, 31, 31   r3 = CR0[SO] */
    0x38000001,                      /* li r0, 1 */
    0x44000002,                      /* sc             exit(SO) */
};

/* Programs that must be killed. The kernel page is at TEST_KPAGE. */
#define TEST_KPAGE (VM_BASE + 0x400000)
static const uint32_t prog_store_null[] = {
    0x38800000,                      /* li r4, 0 */
    0x90840000,                      /* stw r4, 0(r4)     DSI at 0 */
};
static const uint32_t prog_illegal[] = { 0x00000000 };              /* illegal opcode */
static const uint32_t prog_privileged[] = { 0x7c6000a6 };           /* mfmsr r3: proves PR is set */
static const uint32_t prog_jump_kernel[] = {
    0x3c60c000,                      /* lis r3, 0xc000 */
    0x7c6903a6,                      /* mtctr r3 */
    0x4e800420,                      /* bctr              ISI in kernel RAM */
};
static const uint32_t prog_jump_kpage[] = {
    0x3c60f040,                      /* lis r3, 0xf040    a mapped kernel page */
    0x7c6903a6,                      /* mtctr r3 */
    0x4e800420,                      /* bctr */
};
static const uint32_t prog_read_ram[] = {
    0x3c60c000,                      /* lis r3, 0xc000 */
    0x80830000,                      /* lwz r4, 0(r3)     kernel RAM: BATs must not apply */
};
static const uint32_t prog_read_kpage[] = {
    0x3c60f040,                      /* lis r3, 0xf040 */
    0x80830000,                      /* lwz r4, 0(r3) */
};
static const uint32_t prog_write_kpage[] = {
    0x3c60f040,                      /* lis r3, 0xf040 */
    0x38800001,                      /* li r4, 1 */
    0x90830000,                      /* stw r4, 0(r3) */
};
static const uint32_t prog_write_ro[] = {
    0x3c601000,                      /* lis r3, 0x1000    this very page, mapped read-only */
    0x38800001,                      /* li r4, 1 */
    0x90830000,                      /* stw r4, 0(r3) */
};

/* read and write. Every one ends with exit(r3), so the status is the result or
 * the errno of the call. */
static const uint32_t prog_write_ok[] = {
    0x38000003,                      /* li r0, 3       write */
    0x38600001,                      /* li r3, 1 */
    0x3c801000,                      /* lis r4, 0x1000 */
    0x60840020,                      /* ori r4, r4, 0x20   the string below */
    0x38a0000a,                      /* li r5, 10 */
    0x44000002,                      /* sc */
    0x38000001,                      /* li r0, 1 */
    0x44000002,                      /* sc             exit(10) */
    0x75777269, 0x7465206f, 0x6b0a0000,                /* "uwrite ok\n" */
};
static const uint32_t prog_write_efault[] = {           /* 0xdead0000: not mapped */
    0x38000003, 0x38600001, 0x3c80dead, 0x38a00010, 0x44000002, 0x38000001, 0x44000002,
};
static const uint32_t prog_write_kernel[] = {           /* 0xc0000000: kernel RAM */
    0x38000003, 0x38600001, 0x3c80c000, 0x38a00010, 0x44000002, 0x38000001, 0x44000002,
};
static const uint32_t prog_write_ebadf[] = {            /* fd 5 */
    0x38000003, 0x38600005, 0x38800000, 0x38a00000, 0x44000002, 0x38000001, 0x44000002,
};
static const uint32_t prog_read_efault[] = {            /* read(0, 0xdead0000, 16) */
    0x38000002, 0x38600000, 0x3c80dead, 0x38a00010, 0x44000002, 0x38000001, 0x44000002,
};
static const uint32_t prog_read_ebadf[] = {             /* read(1, ...) */
    0x38000002, 0x38600001, 0x38800000, 0x38a00000, 0x44000002, 0x38000001, 0x44000002,
};
static const uint32_t prog_read_zero[] = {              /* read(0, 0, 0) must not wait */
    0x38000002, 0x38600000, 0x38800000, 0x38a00000, 0x44000002, 0x38000001, 0x44000002,
};

#define TEST_BASE 0x10000000u

/* Run a hand-written program; -1000 if it could not be set up. */
static int run_words(const uint32_t *code, uint32_t bytes, uint32_t prot)
{
    struct proc *p = proc_create();
    int status;

    if (!p)
        return -1000;
    if (proc_map_bytes(p, TEST_BASE, code, bytes, prot)) {
        proc_destroy(p);
        return -1000;
    }
    status = proc_enter(p, TEST_BASE, USER_STACK_TOP - 16);
    proc_destroy(p);
    return status;
}

void proc_selftest(void)
{
    uint32_t free0 = pmm_free_pages(), kpa = pmm_alloc(1);
    volatile uint32_t canary = 0x5a5a1234;   /* kernel registers survive the trip */
    const char *test_name = "proc self-test";
    int bad = 0;

    FAIL_IF(run_words(prog_exit42, sizeof prog_exit42, VM_WRITE) != 42);
    FAIL_IF(run_words(prog_exit42, sizeof prog_exit42, VM_WRITE) != 42);   /* and again */
    FAIL_IF(run_words(prog_enosys_errno, sizeof prog_enosys_errno, VM_WRITE) != 38);
    FAIL_IF(run_words(prog_enosys_so, sizeof prog_enosys_so, VM_WRITE) != 1);

    /* user faults kill the process, not the kernel; the next program still runs.
     * Status is 0x80 | vector >> 8: 0x83 for DSI, 0x84 for ISI, 0x87 for program. */
    FAIL_IF(!kpa || vm_map(TEST_KPAGE, kpa, 1, VM_WRITE) != 0);
    FAIL_IF(run_words(prog_store_null, sizeof prog_store_null, VM_WRITE) != 0x83);
    FAIL_IF(run_words(prog_exit42, sizeof prog_exit42, VM_WRITE) != 42);
    FAIL_IF(run_words(prog_illegal, sizeof prog_illegal, VM_WRITE) != 0x87);
    FAIL_IF(run_words(prog_privileged, sizeof prog_privileged, VM_WRITE) != 0x87);
    FAIL_IF(run_words(prog_jump_kernel, sizeof prog_jump_kernel, VM_WRITE) != 0x84);
    FAIL_IF(run_words(prog_jump_kpage, sizeof prog_jump_kpage, VM_WRITE) != 0x84);
    FAIL_IF(run_words(prog_read_ram, sizeof prog_read_ram, VM_WRITE) != 0x83);
    FAIL_IF(run_words(prog_read_kpage, sizeof prog_read_kpage, VM_WRITE) != 0x83);
    FAIL_IF(run_words(prog_write_kpage, sizeof prog_write_kpage, VM_WRITE) != 0x83);
    FAIL_IF(run_words(prog_write_ro, sizeof prog_write_ro, 0) != 0x83);
    FAIL_IF(run_words(prog_exit42, sizeof prog_exit42, VM_WRITE) != 42);

    /* write and read: results and errors come back in r3 */
    FAIL_IF(run_words(prog_write_ok, sizeof prog_write_ok, VM_WRITE) != 10);
    FAIL_IF(run_words(prog_write_efault, sizeof prog_write_efault, VM_WRITE) != 14);
    FAIL_IF(run_words(prog_write_kernel, sizeof prog_write_kernel, VM_WRITE) != 14);
    FAIL_IF(run_words(prog_write_ebadf, sizeof prog_write_ebadf, VM_WRITE) != 9);
    FAIL_IF(run_words(prog_read_efault, sizeof prog_read_efault, VM_WRITE) != 14);
    FAIL_IF(run_words(prog_read_ebadf, sizeof prog_read_ebadf, VM_WRITE) != 9);
    FAIL_IF(run_words(prog_read_zero, sizeof prog_read_zero, VM_WRITE) != 0);
    FAIL_IF(kpa && vm_unmap(TEST_KPAGE, 1) != 0);
    FAIL_IF(kpa && pmm_free(kpa, 1) != 0);

    FAIL_IF(canary != 0x5a5a1234);
    FAIL_IF(current_proc != 0);
    FAIL_IF(aspace_current() != aspace_kernel());
    FAIL_IF(pmm_free_pages() != free0);
    printk("proc self-test: %s\n", bad ? "FAILED" : "ok");
}
