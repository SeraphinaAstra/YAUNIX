/* Boot stage: the part of YAUNIX that still talks to Open Firmware. It runs at
 * its physical address with the firmware's MMU setup, collects what the kernel
 * needs (memory, screen, USB, device tree), then switches to the kernel proper
 * at its virtual address and never comes back. */
#include <stdint.h>
#include "bootinfo.h"
#include "layout.h"
#include "of.h"

extern char kernel_blob[], kernel_blob_end[], _kend[];
void mmu_enter(uint32_t segs, uint32_t fb_batu, uint32_t fb_batl,
               uint32_t entry, uint32_t arg) __attribute__((noreturn));

static struct bootinfo bootinfo __attribute__((section(".bootdata")));

/* Boot stage messages go to the firmware console and into bootinfo, so the
 * kernel can show them again once the firmware screen is gone. */
static void say(const char *s)
{
    uint32_t n = 0;

    of_puts(s);
    while (bootinfo.msg[n])
        n++;
    while (*s && n < sizeof bootinfo.msg - 1)
        bootinfo.msg[n++] = *s++;
}

static void say_hex(uint32_t v)
{
    char t[9];

    for (int i = 0; i < 8; i++)
        t[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    t[8] = 0;
    say(t);
}

static _Noreturn void give_up(const char *why)
{
    say(why);
    say("\nstaying in the firmware\n");
    of_exit();
    for (;;)
        ;
}

/* The firmware wrote the kernel with the data cache; the CPU will fetch it
 * through the instruction cache. */
static void flush_kernel(void)
{
    for (char *p = (char *)((uintptr_t)kernel_blob & ~31u); p < kernel_blob_end; p += 32)
        __asm__ volatile("dcbst 0,%0; sync; icbi 0,%0" :: "r"(p) : "memory");
    __asm__ volatile("sync; isync");
}

void boot_main(of_entry_t entry)
{
    struct bootinfo *bi = &bootinfo;
    uint32_t top = 0, segs;

    of_init(entry);
    of_puts("\nYAUNIX boot stage\n");
    bi->magic = BOOT_MAGIC;
    bi->kernel_phys = KERNEL_PHYS;
    bi->kernel_end = (uint32_t)_kend;

    if (of_framebuffer(&bi->fb) || bi->fb.addr < 0x10000000)
        give_up("no usable framebuffer");
    bi->nram = of_memory(bi->ram, BOOT_MAX_RAM);
    if (!bi->nram)
        give_up("no memory map from the firmware");
    for (uint32_t i = 0; i < bi->nram; i++)
        if (bi->ram[i].base + bi->ram[i].size > top && bi->ram[i].base < LOWMEM_MAX)
            top = bi->ram[i].base + bi->ram[i].size;
    if (top > LOWMEM_MAX)
        top = LOWMEM_MAX;
    segs = (top + 0x0fffffff) >> 28;
    if (segs < 1)
        segs = 1;
    bi->nusb = of_find_ohci(bi->usb, BOOT_MAX_USB);
    bi->timebase_hz = of_timebase_hz();

    /* Copy the firmware's device tree to memory right behind the kernel. */
    /* claiming memory changes the tree (/memory available), so leave slack */
    uint32_t size = of_tree_size();

    if (size)
        size = (size + 4096 + 4095) & ~4095u;

    uint32_t claimed = size ? of_claim(bi->kernel_end, size) : 0;

    if (claimed == bi->kernel_end &&
        of_tree_build((void *)(uintptr_t)bi->kernel_end, size) > 0) {
        bi->fdt_phys = bi->kernel_end;
        bi->fdt_size = size;
    } else {
        say("no device tree copy: claim at ");
        say_hex(bi->kernel_end);
        say(" gave ");
        say_hex(claimed);
        say(", size ");
        say_hex(size);
        say("\n");
    }

    say("entering the kernel\n");
    flush_kernel();
    mmu_enter(segs, (bi->fb.addr & 0xf0000000) | 0x1ffe,
              (bi->fb.addr & 0xf0000000) | 0x2a, KERNEL_VIRT,
              (uint32_t)(uintptr_t)bi + KERNEL_BASE);
}
