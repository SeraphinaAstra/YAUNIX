/* Exception vectors and the crash dump. */
#include <stdint.h>
#include "fb.h"
#include "trap.h"

void exc_common(void);

static const uint16_t vectors[] = {
    0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800,
    0x900, 0xc00, 0xd00, 0xf00, 0xf20, 0x1300, 0x1400, 0x1600
};

void trap_install(void)
{
    for (unsigned i = 0; i < sizeof vectors / sizeof *vectors; i++) {
        volatile uint32_t *v = (volatile uint32_t *)(uintptr_t)vectors[i];

        v[0] = 0x7c7143a6;                              /* mtsprg 1, r3 */
        v[1] = 0x38600000 | vectors[i];                 /* li r3, vector */
        v[2] = 0x48000002 | ((uintptr_t)exc_common & 0x03fffffc); /* ba */
        for (int j = 0; j < 3; j++)
            __asm__ volatile("dcbst 0,%0; sync; icbi 0,%0" :: "r"(v + j) : "memory");
    }
    __asm__ volatile("sync; isync");
}

static void field(const char *name, uint32_t v)
{
    fb_puts(name);
    fb_hex(v);
    fb_puts("\n");
}

void exception_report(uint32_t vec, uint32_t pc, uint32_t msr, uint32_t dar,
                      uint32_t dsisr, uint32_t lr, uint32_t sp)
{
    fb_puts("\n*** EXCEPTION ***\n");
    field("vector ", vec);
    field("pc     ", pc);
    field("msr    ", msr);
    field("lr     ", lr);
    field("sp     ", sp);
    field("dar    ", dar);
    field("dsisr  ", dsisr);
    fb_puts("halted. hold the power button.\n");
    for (;;)
        ;
}
