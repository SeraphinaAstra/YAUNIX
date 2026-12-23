/* YAUNIX PowerPC kernel proper: a tiny prompt on the framebuffer and USB keyboard. */
#include <yaunix/errno.h>
#include "bootinfo.h"
#include "console.h"
#include "kheap.h"
#include "layout.h"
#include "ramfs.h"
#include "usb.h"
#include "panic.h"
#include "printk.h"
#include "pmm.h"
#include "proc.h"
#include "trap.h"
#include "elf.h"
#include "exec.h"
#include "fuzz.h"
#include "initrd.h"
#include "uaccess.h"
#include "vm.h"
#include "version.h"

#define HEAP_SIZE (4u << 20)

static char heap_area[HEAP_SIZE] __attribute__((aligned(4096)));

static struct bootinfo boot;

static void memory_init(void)
{
    /* everything below the end of the kernel image is ours already, and so is
     * the device tree copy behind it */
    struct memregion keep[2] = { { 0, boot.kernel_end }, { boot.fdt_phys, boot.fdt_size } };

    pmm_init(boot.ram, boot.nram, keep, boot.fdt_size ? 2 : 1);
}

static void memory_report(void)
{
    for (uint32_t i = 0; i < boot.nram; i++)
        printk("ram at %08x, %u MB\n", boot.ram[i].base, boot.ram[i].size >> 20);
    printk("%u free pages (%u MB), using RAM below %u MB\n",
           pmm_free_pages(), pmm_free_pages() >> 8, PMM_LIMIT >> 20);
}

/* Map the 256M segment holding the USB registers, uncached and guarded.
 * Temporary: needs a spare data BAT, and the page tables will replace it. */
static void map_mmio(uint32_t addr)
{
    uint32_t base = addr & 0xf0000000;

    __asm__ volatile("sync; mtdbatl 2,%0; mtdbatu 2,%1; isync"
                     :: "r"(base | 0x2a), "r"(base | 0x1ffe) : "memory");
}

static void usb_start(void)
{
    uint32_t usb[BOOT_MAX_USB], seg = 0;
    int usable = 0;

    for (uint32_t i = 0; i < boot.nusb; i++) {
        uint32_t s = boot.usb[i] >> 28;

        if (s == 0 || (seg && s != seg && s != boot.fb.addr >> 28))
            continue;
        if (s != boot.fb.addr >> 28 && !seg)
            map_mmio(boot.usb[i]), seg = s;
        usb[usable++] = boot.usb[i];
    }
    if (!usb_init(usb, usable, boot.timebase_hz))
        con_puts("no USB keyboard found; hold the power button\n");
}

static void dt_info(void)
{
    if (!boot.fdt_size)
        printk("no device tree\n");
    else
        printk("device tree: %u bytes at physical %08x\n", boot.fdt_size, boot.fdt_phys);
}

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* Allocate, free and reuse, then fill the heap to make sure it fails cleanly. */
static void memtest(void)
{
    char *a = kmalloc(100), *b = kmalloc(200), *c;
    static void *blocks[16];
    int n = 0;

    con_puts("a "); con_hex((uintptr_t)a);
    con_puts("  b "); con_hex((uintptr_t)b);
    kfree(a);
    c = kmalloc(100);
    con_puts(c == a ? "\nfreed block reused: ok\n" : "\nfreed block reused: FAIL\n");
    con_puts(kfree(c + 1) ? "bad free rejected: ok\n" : "bad free rejected: FAIL\n");
    kfree(b);
    kfree(c);
    while (n < 16 && (blocks[n] = kmalloc(1u << 20)))
        n++;
    con_puts("1M blocks before full: "); con_hex(n); con_putc('\n');
    while (n)
        kfree(blocks[--n]);
}

static int starts(const char *s, const char *prefix)
{
    while (*prefix && *s == *prefix)
        s++, prefix++;
    return !*prefix;
}

/* run path [args]: load a program from the RAM filesystem and run it. */
static void run_program(const char *rest)
{
    static char buf[64];
    const char *argv[EXEC_MAX_ARGS];
    int argc = 0, r;
    unsigned n = 0;

    while (*rest == ' ')
        rest++;
    if (!*rest) {
        con_puts("usage: run path [args]\n");
        return;
    }
    while (*rest && n < sizeof buf - 1) {
        if (*rest == ' ') {
            buf[n++] = 0;
            while (*rest == ' ')
                rest++;
            continue;
        }
        if (n == 0 || buf[n - 1] == 0) {
            if (argc == EXEC_MAX_ARGS)
                break;
            argv[argc++] = buf + n;
        }
        buf[n++] = *rest++;
    }
    buf[n] = 0;
    r = exec_run(argv[0], argc, argv);
    if (r == -ENOENT)
        printk("run: %s: no such file\n", argv[0]);
    else if (r == -ENOEXEC)
        printk("run: %s: not an executable\n", argv[0]);
    else if (r == -ENOMEM)
        printk("run: out of memory\n");
    else if (r < 0)
        printk("run: %s: error %d\n", argv[0], -r);
    else
        printk("exited with status %d\n", r);
}

static void run(const char *cmd)
{
    if (streq(cmd, "help"))
        con_puts("help  ver  ls  cat  mem  vm  dmesg  dt  test  fuzz  run  crash  panic  exit\n");
    else if (streq(cmd, "ver"))
        printk("YAUNIX ppc32, build " YAUNIX_VERSION "\n");
    else if (streq(cmd, "ls"))
        ramfs_ls("/");
    else if (starts(cmd, "ls "))
        ramfs_ls(cmd + 3);
    else if (starts(cmd, "cat "))
        ramfs_cat(cmd + 4);
    else if (starts(cmd, "cat"))
        con_puts("usage: cat path\n");
    else if (streq(cmd, "mem"))
        memtest(), memory_report();
    else if (streq(cmd, "vm"))
        printk("hashed table at %08x, %u entries in use\n", vm_htab_phys(), vm_htab_used());
    else if (streq(cmd, "dt"))
        dt_info();
    else if (streq(cmd, "dmesg"))
        dmesg();
    else if (streq(cmd, "test"))
        printk_selftest(), pmm_selftest(), vm_selftest(), aspace_selftest(),
            uaccess_selftest(), proc_selftest(), initrd_selftest(), elf_selftest();
    else if (starts(cmd, "run"))
        run_program(cmd + 3);
    else if (starts(cmd, "fuzz")) {            /* fuzz [seed [scale]] */
        uint32_t arg[2] = { 1, 1 };
        const char *s = cmd + 4;

        for (int k = 0; k < 2; k++) {
            while (*s == ' ')
                s++;
            if (*s >= '0' && *s <= '9')
                for (arg[k] = 0; *s >= '0' && *s <= '9'; s++)
                    arg[k] = arg[k] * 10 + (*s - '0');
        }
        fuzz(arg[0], arg[1]);
    } else if (streq(cmd, "panic"))
        panic("requested from the prompt");
    else if (streq(cmd, "crash"))
        __asm__ volatile("trap");
    else if (streq(cmd, "exit"))
        con_puts("the firmware is gone; hold the power button\n");
    else if (*cmd)
        con_puts("unknown command\n");
}

void kmain(const struct bootinfo *from_boot)
{
    char line[64];
    unsigned n = 0;
    int c;

    boot = *from_boot;                 /* the boot stage's copy is not ours to keep */
    con_init(&boot.fb);
    trap_install();
    printk("\nYAUNIX ppc32 booting, build " YAUNIX_VERSION "\n");
    if (boot.magic != BOOT_MAGIC)
        panic("no boot information");
    if (boot.msg[0])
        printk("boot: %s", boot.msg);
    memory_init();
    vm_init();
    memory_report();
    dt_info();
    if (kheap_init(heap_area, HEAP_SIZE))
        con_puts("no memory for the kernel heap\n");
    else if (ramfs_init())
        con_puts("no memory for the RAM filesystem\n");
    else if (initrd_load(initrd_start, initrd_end - initrd_start) < 0)
        con_puts("the RAM disk is damaged or memory ran out\n");
    usb_start();
    con_puts("# ");
    for (;;) {
        c = con_getc();
        if (c < 0)
            continue;
        if (c == '\r' || c == '\n') {
            con_putc('\n');
            line[n] = 0;
            run(line);
            n = 0;
            con_puts("# ");
        } else if ((c == 8 || c == 127) && n) {
            n--;
            con_puts("\b \b");
        } else if (c >= 32 && c < 127 && n < sizeof line - 1) {
            line[n++] = c;
            con_putc(c);
        }
    }
}
