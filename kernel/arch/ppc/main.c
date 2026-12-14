/* YAUNIX PowerPC bring-up: a tiny prompt running on Open Firmware I/O. */
#include "of.h"
#include "trap.h"
#include "kheap.h"
#include "ramfs.h"

#define HEAP_SIZE (8u << 20)

void mmu_takeover(uint32_t fb_batu, uint32_t fb_batl);

/* Leave Open Firmware behind. There is no keyboard driver yet, so this ends
 * in a deliberate trap to show the crash dump. */
static void takeover(void)
{
    struct fbinfo fb;

    if (of_framebuffer(&fb) || fb.addr < 0x10000000) {
        of_puts("no usable framebuffer\n");
        return;
    }
    of_puts("taking over; the keyboard stops working here\n");
    of_quiesce();
    mmu_takeover((fb.addr & 0xf0000000) | 0x1ffe, (fb.addr & 0xf0000000) | 0x2a);
    fb_init(&fb);
    trap_install();
    fb_puts("YAUNIX owns the MMU and the screen.\nfb ");
    fb_hex(fb.addr);
    fb_puts(" depth ");
    fb_hex(fb.depth);
    fb_puts("\ntesting the exception path...\n");
    __asm__ volatile("trap");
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

static int starts(const char *s, const char *prefix)
{
    while (*prefix && *s == *prefix)
        s++, prefix++;
    return !*prefix;
}

static void run(const char *cmd)
{
    if (streq(cmd, "help"))
        of_puts("help  ver  ls  cat  mem  takeover  exit\n");
    else if (streq(cmd, "ver"))
        of_puts("YAUNIX ppc32, milestone 1\n");
    else if (streq(cmd, "ls"))
        ramfs_ls("/");
    else if (starts(cmd, "ls /"))
        ramfs_ls(cmd + 3);
    else if (starts(cmd, "cat /"))
        ramfs_cat(cmd + 4);
    else if (starts(cmd, "cat"))
        of_puts("usage: cat /path\n");
    else if (streq(cmd, "mem"))
        memtest();
    else if (streq(cmd, "takeover"))
        takeover();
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
    of_puts("\nYAUNIX booting on PowerPC\n");
    if (kheap_init(of_claim(HEAP_SIZE, 0x1000), HEAP_SIZE))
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
