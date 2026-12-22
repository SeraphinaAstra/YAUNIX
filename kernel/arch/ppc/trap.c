/* Exception vectors and the crash dump. */
#include <stdint.h>
#include "panic.h"
#include "printk.h"
#include "layout.h"
#include "trap.h"
#include "trapframe.h"
#include "usermode.h"
#include "ksyscall.h"
#include "proc.h"
#include "vm.h"

void exc_common(void);

/* The exception stack. exc.S finds its physical top in SPRG0. */
static char exc_stack[8192] __attribute__((aligned(16)));

static const uint16_t vectors[] = {
    0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800,
    0x900, 0xc00, 0xd00, 0xf00, 0xf20, 0x1300, 0x1400, 0x1600
};

void trap_install(void)
{
    for (unsigned i = 0; i < sizeof vectors / sizeof *vectors; i++) {
        volatile uint32_t *v = phys_to_virt(vectors[i]);

        v[0] = 0x7c7143a6;                              /* mtsprg 1, r3 */
        v[1] = 0x38600000 | vectors[i];                 /* li r3, vector */
        /* the stub runs with translation off, so it branches to a physical address */
        v[2] = 0x48000002 | (virt_to_phys(exc_common) & 0x03fffffc);   /* ba */
        for (int j = 0; j < 3; j++)
            __asm__ volatile("dcbst 0,%0; sync; icbi 0,%0" :: "r"(v + j) : "memory");
    }
    __asm__ volatile("mtsprg 0,%0" :: "r"(virt_to_phys(exc_stack + sizeof exc_stack)));
    __asm__ volatile("sync; isync");
}

void exception_report(uint32_t vec, uint32_t pc, uint32_t msr, uint32_t dar,
                      uint32_t dsisr, uint32_t lr, uint32_t sp)
{
    static int reporting;

    if (reporting++)             /* a fault while reporting: stop quietly */
        for (;;)
            ;
    printk("<0>\n*** EXCEPTION 0x%x ***\n", vec);
    printk("<0>pc %08x  msr %08x  lr %08x\n", pc, msr, lr);
    printk("<0>sp %08x  dar %08x  dsisr %08x\n", sp, dar, dsisr);
    printk("<0>at:\n");
    print_address(pc);
    printk("<0>lr:\n");
    print_address(lr);
    printk("<0>callers:\n");
    backtrace(sp);
    printk("<0>halted. hold the power button.\n");
    for (;;)
        ;
}

/* Called from exc.S with every register saved in tf. Returning resumes the
 * interrupted code, so it only returns for faults that were repaired. */
int exc_depth;

void exc_dispatch(struct trapframe *tf)
{
    if (!exc_depth++) {
        int user = !!(tf->srr1 & MSR_PR);

        if (user && tf->vec == 0xc00) {                     /* sc from user mode */
            syscall_dispatch(tf);
            exc_depth--;
            return;
        }
        /* A fault from user mode at a kernel address is never repaired: the
         * page is there, but user mode may not touch it, so it would fault again
         * for ever. */
        if (tf->vec == 0x300 && (!user || tf->dar < USER_END) &&
            vm_fault(tf->dar, !!(tf->dsisr & 0x02000000), 0)) {
            exc_depth--;
            return;
        }
        if (tf->vec == 0x400 && (!user || tf->srr0 < USER_END) &&
            vm_fault(tf->srr0, 0, 1)) {
            exc_depth--;
            return;
        }
        if (user)
            proc_fault(tf);          /* kills the process; does not return */
    }
    exception_report(tf->vec, tf->srr0, tf->srr1, tf->dar, tf->dsisr, tf->lr,
                     tf->gpr[1]);
}
