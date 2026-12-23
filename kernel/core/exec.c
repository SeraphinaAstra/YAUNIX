/* Start a program from the RAM filesystem and run it to completion (M1). */
#include <stdint.h>
#include <yaunix/errno.h>
#include "elf.h"
#include "exec.h"
#include "layout.h"
#include "pmm.h"
#include "proc.h"
#include "ramfs.h"
#include "string.h"
#include "vm.h"

#define AT_NULL   0
#define AT_PAGESZ 6

/* Write to a user address through the kernel's mapping (the stack is mapped). */
static void poke(struct aspace *as, uint32_t va, const void *src, uint32_t n)
{
    const uint8_t *s = src;

    while (n) {
        uint32_t chunk = PAGE_SIZE - (va & (PAGE_SIZE - 1));

        if (chunk > n)
            chunk = n;
        memcpy((uint8_t *)phys_to_virt(aspace_resolve(as, va)), s, chunk);
        va += chunk;
        s += chunk;
        n -= chunk;
    }
}

static void poke32(struct aspace *as, uint32_t va, uint32_t v)
{
    poke(as, va, &v, 4);
}

/* argc, argv, a NULL, no environment, a NULL, the auxiliary vector, the strings
 * (docs/USER.md section 5). Returns the stack pointer, or 0 if it does not fit. */
static uint32_t build_stack(struct proc *p, int argc, const char *const *argv)
{
    uint32_t str = USER_STACK_TOP, addr[EXEC_MAX_ARGS], sp, words, w;
    uint32_t total = 0;

    for (int i = 0; i < argc; i++)
        total += strlen(argv[i]) + 1;
    if (total > 2048)
        return 0;
    for (int i = argc - 1; i >= 0; i--) {
        uint32_t n = strlen(argv[i]) + 1;

        str -= n;
        addr[i] = str;
        poke(p->as, str, argv[i], n);
    }
    words = 1 + argc + 1 + 1 + 4;               /* argc, argv, NULL, envp NULL, auxv */
    sp = (str - 4 * words) & ~15u;
    w = sp;
    poke32(p->as, w, argc); w += 4;
    for (int i = 0; i < argc; i++, w += 4)
        poke32(p->as, w, addr[i]);
    poke32(p->as, w, 0); w += 4;                /* end of argv */
    poke32(p->as, w, 0); w += 4;                /* end of envp */
    poke32(p->as, w, AT_PAGESZ); w += 4;
    poke32(p->as, w, PAGE_SIZE); w += 4;
    poke32(p->as, w, AT_NULL); w += 4;
    poke32(p->as, w, 0);
    return sp;
}

int exec_run(const char *path, int argc, const char *const *argv)
{
    const uint8_t *img;
    uint32_t len, entry, sp;
    struct trapframe regs;
    struct proc *p;
    int r, status;

    if (argc > EXEC_MAX_ARGS)
        return -E2BIG;
    r = ramfs_image(path, &img, &len);
    if (r)
        return r == -1 ? -ENOENT : -ENOEXEC;
    p = proc_create();
    if (!p)
        return -ENOMEM;
    r = elf_load(p, img, len, &entry);
    if (r) {
        proc_destroy(p);
        return r;
    }
    sp = build_stack(p, argc, argv);
    if (!sp) {
        proc_destroy(p);
        return -E2BIG;
    }
    memset(&regs, 0, sizeof regs);
    regs.gpr[3] = argc;
    regs.gpr[4] = sp + 4;
    regs.gpr[5] = sp + 4 + 4 * (argc + 1);
    status = proc_enter_regs(p, entry, sp, &regs);
    proc_destroy(p);
    return status;
}
