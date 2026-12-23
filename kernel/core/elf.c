/* ELF32 loader. See docs/USER.md section 6. */
#include <stdint.h>
#include <yaunix/errno.h>
#include "cache.h"
#include "elf.h"
#include "layout.h"
#include "pmm.h"
#include "printk.h"
#include "proc.h"
#include "selftest.h"
#include "string.h"
#include "vm.h"

#define EHDR   52u
#define PHDR   32u
#define PT_LOAD    1u
#define PT_DYNAMIC 2u
#define PT_INTERP  3u
#define PF_X 1u
#define PF_W 2u

static uint32_t be16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

struct seg {
    uint32_t off, vaddr, filesz, memsz, flags;
};

/* Check everything; fill loads[] and *nloads. 0 or -ENOEXEC. Nothing is mapped. */
static int parse(const uint8_t *img, uint32_t len, struct seg *loads, int *nloads, uint32_t *entry)
{
    uint32_t phoff, phnum, e;
    int n = 0;

    if (len < EHDR || memcmp(img, "\177ELF", 4))
        return -ENOEXEC;
    if (img[4] != 1 || img[5] != 2 || img[6] != 1)      /* 32 bit, big endian, version 1 */
        return -ENOEXEC;
    if (be16(img + 16) != 2 || be16(img + 18) != 20)    /* ET_EXEC, EM_PPC */
        return -ENOEXEC;
    if (be16(img + 42) != PHDR)
        return -ENOEXEC;
    phnum = be16(img + 44);
    phoff = be32(img + 28);
    e = be32(img + 24);
    if (!phnum || phnum > 16 || phoff > len || phnum * PHDR > len - phoff)
        return -ENOEXEC;
    for (uint32_t i = 0; i < phnum; i++) {
        const uint8_t *h = img + phoff + i * PHDR;
        uint32_t type = be32(h);
        struct seg s;

        if (type == PT_INTERP || type == PT_DYNAMIC)
            return -ENOEXEC;
        if (type != PT_LOAD)
            continue;
        s.off = be32(h + 4);
        s.vaddr = be32(h + 8);
        s.filesz = be32(h + 16);
        s.memsz = be32(h + 20);
        s.flags = be32(h + 24);
        if (!s.memsz)
            continue;
        if (s.filesz > s.memsz || s.off > len || s.filesz > len - s.off)
            return -ENOEXEC;
        if (s.vaddr < USER_BASE || s.vaddr > ELF_LIMIT || s.memsz > ELF_LIMIT - s.vaddr)
            return -ENOEXEC;
        if (n == ELF_MAX_LOADS)
            return -ENOEXEC;
        for (int k = 0; k < n; k++)                     /* no two segments share a byte */
            if (s.vaddr < loads[k].vaddr + loads[k].memsz && loads[k].vaddr < s.vaddr + s.memsz)
                return -ENOEXEC;
        loads[n++] = s;
    }
    if (!n)
        return -ENOEXEC;
    for (int k = 0; k < n; k++)                         /* the entry point is inside code */
        if ((loads[k].flags & PF_X) && e >= loads[k].vaddr && e - loads[k].vaddr < loads[k].filesz) {
            *nloads = n;
            *entry = e;
            return 0;
        }
    return -ENOEXEC;
}

int elf_load(struct proc *p, const uint8_t *img, uint32_t len, uint32_t *entry)
{
    struct seg loads[ELF_MAX_LOADS];
    int n, r;
    uint32_t top = 0;

    r = parse(img, len, loads, &n, entry);
    if (r)
        return r;
    /* a page is writable if any segment on it is */
    for (int k = 0; k < n; k++) {
        uint32_t first = loads[k].vaddr & ~(PAGE_SIZE - 1);
        uint32_t last = (loads[k].vaddr + loads[k].memsz - 1) & ~(PAGE_SIZE - 1);
        uint32_t prot = (loads[k].flags & PF_W) ? VM_WRITE : 0;

        for (uint32_t pg = first;; pg += PAGE_SIZE) {
            if (!aspace_resolve(p->as, pg)) {
                uint32_t pa = pmm_alloc(1);

                if (!pa)
                    return -ENOMEM;
                memset(phys_to_virt(pa), 0, PAGE_SIZE);
                if (aspace_map(p->as, pg, pa, 1, prot)) {
                    pmm_free(pa, 1);
                    return -ENOMEM;
                }
            } else if (prot && !aspace_access(p->as, pg, 1)) {
                aspace_protect(p->as, pg, 1, VM_WRITE);
            }
            if (pg == last)
                break;
        }
        if (loads[k].vaddr + loads[k].memsz > top)
            top = loads[k].vaddr + loads[k].memsz;
    }
    /* the bytes go in through the kernel's own mapping, whatever the rights */
    for (int k = 0; k < n; k++) {
        uint32_t a = loads[k].vaddr, end = a + loads[k].filesz;

        while (a < end) {
            uint32_t chunk = PAGE_SIZE - (a & (PAGE_SIZE - 1));
            uint8_t *dst = phys_to_virt(aspace_resolve(p->as, a));

            if (chunk > end - a)
                chunk = end - a;
            memcpy(dst, img + loads[k].off + (a - loads[k].vaddr), chunk);
            if (loads[k].flags & PF_X)
                icache_sync(dst, chunk);
            a += chunk;
        }
    }
    p->heap_base = p->brk = (top + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    return 0;
}

/* ---- self-test ------------------------------------------------------- */

/* One code segment (R+X) and one data segment (RW, with bss) on the same page. */
static const uint32_t code[] = {
    0x3c801000,                      /* lis r4, 0x1000 */
    0x38a0005a,                      /* li r5, 0x5a */
    0x90a40100,                      /* stw r5, 0x100(r4)   in the data segment, on the code's page */
    0x80640100,                      /* lwz r3, 0x100(r4) */
    0x38000001,                      /* li r0, 1 */
    0x44000002,                      /* sc                  exit(0x5a) */
};

#define IMG_LEN 164u
static uint8_t img[IMG_LEN], bad_img[IMG_LEN];

static void put16(uint8_t *b, uint32_t off, uint32_t v) { b[off] = v >> 8; b[off + 1] = v; }
static void put32(uint8_t *b, uint32_t off, uint32_t v)
{
    put16(b, off, v >> 16);
    put16(b, off + 2, v);
}

static void make_image(void)
{
    memset(img, 0, sizeof img);
    memcpy(img, "\177ELF\1\2\1", 7);
    put16(img, 16, 2);                              /* ET_EXEC */
    put16(img, 18, 20);                             /* EM_PPC */
    put32(img, 20, 1);
    put32(img, 24, 0x10000000);                     /* entry */
    put32(img, 28, EHDR);                           /* phoff */
    put16(img, 40, EHDR);
    put16(img, 42, PHDR);
    put16(img, 44, 2);
    put32(img, 52 + 0, PT_LOAD);                    /* code: file bytes 128..151 */
    put32(img, 52 + 4, 128);
    put32(img, 52 + 8, 0x10000000);
    put32(img, 52 + 16, sizeof code);
    put32(img, 52 + 20, sizeof code);
    put32(img, 52 + 24, 5);
    put32(img, 84 + 0, PT_LOAD);                    /* data: 4 file bytes, 8 KB in memory */
    put32(img, 84 + 4, 160);
    put32(img, 84 + 8, 0x10000100);
    put32(img, 84 + 16, 4);
    put32(img, 84 + 20, 0x2000);
    put32(img, 84 + 24, 6);
    for (unsigned i = 0; i < sizeof code / 4; i++)
        put32(img, 128 + 4 * i, code[i]);
    put32(img, 160, 0xdeadbeef);
}

/* Load the image after `damage`, expecting want; leaks nothing either way. */
static int try_load(uint32_t len, int want, int *run_status)
{
    uint32_t free0 = pmm_free_pages(), entry = 0;
    struct proc *p = proc_create();
    int r, ok = 1;

    if (!p)
        return 0;
    r = elf_load(p, bad_img, len, &entry);
    if (r != want)
        ok = 0;
    if (!r && run_status)
        *run_status = proc_enter(p, entry, USER_STACK_TOP - 16);
    proc_destroy(p);
    return ok && pmm_free_pages() == free0;
}

void elf_selftest(void)
{
    const char *test_name = "elf self-test";
    int bad = 0, status = -1;

    make_image();
    memcpy(bad_img, img, sizeof img);
    FAIL_IF(!try_load(sizeof img, 0, &status));
    FAIL_IF(status != 0x5a);                        /* wrote to the shared page, read it back */

    /* every one of these must be refused, with nothing left behind */
    for (int k = 0; k < 13; k++) {
        uint32_t len = sizeof img;

        memcpy(bad_img, img, sizeof img);
        switch (k) {
        case 0:  bad_img[1] = 'X'; break;                       /* magic */
        case 1:  bad_img[4] = 2; break;                         /* 64 bit */
        case 2:  bad_img[5] = 1; break;                         /* little endian */
        case 3:  put16(bad_img, 16, 3); break;                  /* ET_DYN */
        case 4:  put16(bad_img, 18, 3); break;                  /* x86 */
        case 5:  put32(bad_img, 52, PT_INTERP); break;          /* wants an interpreter */
        case 6:  put32(bad_img, 52 + 16, 0x100); break;         /* more file than memory is fine, but file past the end */
        case 7:  put32(bad_img, 52 + 8, 0); break;              /* at address 0 */
        case 8:  put32(bad_img, 84 + 8, 0xbffff000u); break;    /* into the stack */
        case 9:  put32(bad_img, 84 + 8, 0x10000010); break;     /* overlaps the code */
        case 10: put32(bad_img, 24, 0x10000100); break;         /* entry in data, not code */
        case 11: put16(bad_img, 44, 200); break;                /* too many headers */
        default: len = 120; break;                              /* cut inside the headers' data */
        }
        FAIL_IF(!try_load(len, -ENOEXEC, 0));
    }
    printk("%s: %s\n", test_name, bad ? "FAILED" : "ok");
}
