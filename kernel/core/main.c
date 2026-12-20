/* YAUNIX PowerPC bring-up: a tiny prompt running on Open Firmware I/O. */
#include "of.h"
#include "trap.h"
#include "kheap.h"
#include "ramfs.h"
#include "usb.h"
#include "panic.h"
#include "printk.h"
#include "pmm.h"
#include "version.h"

#define HEAP_SIZE (4u << 20)

/* Part of the kernel image, so it is mapped after takeover. Memory claimed from
 * the firmware can land above the 256M that we map. */
static char heap_area[HEAP_SIZE] __attribute__((aligned(4096)));

void mmu_takeover(uint32_t fb_batu, uint32_t fb_batl);
extern char _end[];

static struct memregion ram[8];
static int nram;

/* Once the firmware is gone its free memory is ours. Keep back low memory
 * (exception vectors and the kernel image, which holds the heap). */
static void memory_init(void)
{
    struct memregion keep = { 0, (uintptr_t)_end };

    pmm_init(ram, nram, &keep, 1);
}

static void memory_report(void)
{
    for (int i = 0; i < nram; i++)
        printk("ram at %08x, %u MB\n", ram[i].base, ram[i].size >> 20);
    if (!nram)
        printk("no memory map from the firmware\n");
    if (pmm_ready())
        printk("%u free pages (%u MB), using RAM below %u MB\n",
               pmm_free_pages(), pmm_free_pages() >> 8, PMM_LIMIT >> 20);
    else
        printk("page allocator starts at takeover\n");
}

/* Map the 256M segment holding the USB registers, uncached and guarded. */
static void map_mmio(uint32_t addr)
{
    uint32_t base = addr & 0xf0000000;

    __asm__ volatile("sync; mtdbatl 2,%0; mtdbatu 2,%1; isync"
                     :: "r"(base | 0x2a), "r"(base | 0x1ffe) : "memory");
}

/* Leave Open Firmware behind and carry on with our own screen and keyboard. */
static void takeover(int quiesce)
{
    static int done;
    struct fbinfo fb;
    uint32_t usb[4], hz;
    int n, usable = 0;

    if (done) {
        of_puts("already done\n");
        return;
    }
    if (of_framebuffer(&fb) || fb.addr < 0x10000000) {
        of_puts("no usable framebuffer\n");
        return;
    }
    n = of_find_ohci(usb, 4);
    hz = of_timebase_hz();
    nram = of_memory(ram, 8);
    of_puts("taking over\n");
    if (quiesce)             /* off by default: it may power the USB controller down */
        of_quiesce();
    mmu_takeover((fb.addr & 0xf0000000) | 0x1ffe, (fb.addr & 0xf0000000) | 0x2a);
    fb_init(&fb);
    trap_install();
    of_redirect(fb_putc, usb_getc);
    done = 1;
    of_puts("YAUNIX owns the MMU and the screen.\n");
    memory_init();
    memory_report();

    /* One MMIO segment besides the framebuffer's: enough for Apple's layout. */
    uint32_t seg = 0;
    for (int i = 0; i < n; i++) {
        uint32_t s = usb[i] >> 28;

        if (s == 0 || (seg && s != seg && s != fb.addr >> 28))
            continue;
        if (s != fb.addr >> 28 && !seg)
            map_mmio(usb[i]), seg = s;
        usb[usable++] = usb[i];
    }
    if (!usb_init(usb, usable, hz))
        of_puts("no USB keyboard found; hold the power button\n");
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

    of_puts("a "); of_hex((uintptr_t)a);
    of_puts("  b "); of_hex((uintptr_t)b);
    kfree(a);
    c = kmalloc(100);
    of_puts(c == a ? "\nfreed block reused: ok\n" : "\nfreed block reused: FAIL\n");
    of_puts(kfree(c + 1) ? "bad free rejected: ok\n" : "bad free rejected: FAIL\n");
    kfree(b);
    kfree(c);
    while (n < 16 && (blocks[n] = kmalloc(1u << 20)))
        n++;
    of_puts("1M blocks before full: "); of_hex(n); of_putc('\n');
    while (n)
        kfree(blocks[--n]);
}

/* Copy the firmware's device tree into a blob (dtc -I dtb reads it). */
static void dt_copy(void)
{
    uint32_t size = of_tree_size(), nodes, props, skipped;
    void *blob = kmalloc(size);
    int n = blob ? of_tree_build(blob, size) : -1;

    if (n < 0) {
        printk("device tree: no room for %u bytes\n", size);
        return;
    }
    of_tree_stats(&nodes, &props, &skipped);
    printk("device tree: blob at %p, %d bytes, %u nodes, %u properties, %u too big\n",
           blob, n, nodes, props, skipped);
}

static int starts(const char *s, const char *prefix)
{
    while (*prefix && *s == *prefix)
        s++, prefix++;
    return !*prefix;
}

static void run(const char *cmd)
{
    if (streq(cmd, "help"))
        of_puts("help  ver  ls  cat  mem  dmesg  test  takeover  crash  panic  exit\n");
    else if (streq(cmd, "ver"))
        printk("YAUNIX ppc32, build " YAUNIX_VERSION "\n");
    else if (streq(cmd, "ls"))
        ramfs_ls("/");
    else if (starts(cmd, "ls "))
        ramfs_ls(cmd + 3);
    else if (starts(cmd, "cat "))
        ramfs_cat(cmd + 4);
    else if (starts(cmd, "cat"))
        of_puts("usage: cat path\n");
    else if (streq(cmd, "mem"))
        memtest(), memory_report();
    else if (streq(cmd, "dt"))
        dt_copy();
    else if (streq(cmd, "dmesg"))
        dmesg();
    else if (streq(cmd, "test"))
        printk_selftest(), pmm_selftest();
    else if (streq(cmd, "panic"))
        panic("requested from the prompt");
    else if (streq(cmd, "takeover"))
        takeover(0);
    else if (streq(cmd, "takeover quiesce"))
        takeover(1);
    else if (streq(cmd, "crash"))
        __asm__ volatile("trap");
    else if (streq(cmd, "exit"))
        of_exit();
    else if (*cmd)
        of_puts("unknown command\n");
}

void kmain(of_entry_t entry)
{
    char line[64];
    unsigned n = 0;
    int c;

    of_init(entry);
    printk("\nYAUNIX booting on PowerPC\n");
    nram = of_memory(ram, 8);
    if (kheap_init(heap_area, HEAP_SIZE))
        of_puts("no memory for the kernel heap\n");
    else if (ramfs_init())
        of_puts("no memory for the RAM filesystem\n");
    of_puts("# ");
    for (;;) {
        c = of_getc();
        if (c < 0)
            continue;
        if (c == '\r' || c == '\n') {
            of_putc('\n');
            line[n] = 0;
            run(line);
            n = 0;
            of_puts("# ");
        } else if ((c == 8 || c == 127) && n) {
            n--;
            of_puts("\b \b");
        } else if (c >= 32 && c < 127 && n < sizeof line - 1) {
            line[n++] = c;
            of_putc(c);
        }
    }
}
