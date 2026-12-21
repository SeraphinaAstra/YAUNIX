/* Polled USB 1.1 (OHCI) host driver, just enough for keyboards.
 * No interrupts and no hot-plug. DMA addresses are physical: the kernel's address minus KERNEL_BASE.
 * OHCI registers and descriptors are little-endian; this CPU is not. */
#include "console.h"
#include "layout.h"
#include "usb.h"

#define MAX_HC   4
#define MAX_KBD  4

/* registers, as word indices */
enum { REVISION, CONTROL, CMDSTATUS, INTSTATUS, INTENABLE, INTDISABLE, HCCA,
       PERIODCUR, CTRLHEAD, CTRLCUR, BULKHEAD, BULKCUR, DONEHEAD, FMINTERVAL,
       FMREMAINING, FMNUMBER, PERIODICSTART, LSTHRESHOLD, RHA, RHB, RHSTATUS,
       PORT };

struct ed { uint32_t info, tail, head, next; } __attribute__((aligned(16)));
struct td { uint32_t info, cbp, next, be; } __attribute__((aligned(16)));
struct hcca { uint32_t table[32]; uint32_t rest[32]; } __attribute__((aligned(256)));

struct hc {
    volatile uint32_t *reg;
    struct ed ctrl;
    struct td td[4];
    int next_addr;
};

struct kbd {
    struct ed ed;
    struct td td[2];
    int cur, dead;
    uint8_t report[8], prev[8];
} __attribute__((aligned(16)));

static struct hcca hccas[MAX_HC];
static struct hc hcs[MAX_HC];
static struct kbd kbds[MAX_KBD];
static uint8_t setup[8], data[256];
static uint32_t tb_per_ms;
static int nhc, nkbd;

static char queue[32];
static unsigned qhead, qtail;

static uint32_t le32(uint32_t v) { return __builtin_bswap32(v); }
static uint32_t phys(const void *p) { return virt_to_phys(p); }
static void barrier(void) { __asm__ volatile("sync" ::: "memory"); }

static uint32_t rd(struct hc *h, int r)
{
    uint32_t v = h->reg[r];
    __asm__ volatile("eieio" ::: "memory");
    return le32(v);
}

static void wr(struct hc *h, int r, uint32_t v)
{
    barrier();
    h->reg[r] = le32(v);
    barrier();
}

static uint32_t timebase(void)
{
    uint32_t v;
    __asm__ volatile("mftb %0" : "=r"(v));
    return v;
}

static void delay(uint32_t ms)
{
    uint32_t start = timebase();
    while (timebase() - start < ms * tb_per_ms)
        ;
}

static void fill(struct td *td, uint32_t info, const void *buf, int len,
                 const struct td *next)
{
    td->info = le32(info);
    td->cbp = le32(len ? phys(buf) : 0);
    td->be = le32(len ? phys(buf) + len - 1 : 0);
    td->next = le32(phys(next));
}

/* One control transfer through data[]. Returns 0 on success. */
static int control(struct hc *h, int addr, int low, int mps, uint8_t type,
                   uint8_t req, uint16_t value, uint16_t index, uint16_t len)
{
    const uint32_t cc_unused = 0xfu << 28, no_irq = 7u << 21, round = 1u << 18;
    int in = type & 0x80, n = 0, i;

    if (len > sizeof data)
        len = sizeof data;
    setup[0] = type;       setup[1] = req;
    setup[2] = value;      setup[3] = value >> 8;
    setup[4] = index;      setup[5] = index >> 8;
    setup[6] = len;        setup[7] = len >> 8;

    h->ctrl.info = le32(1u << 14);                    /* skip while editing */
    barrier();
    delay(2);

    fill(&h->td[n], cc_unused | no_irq | 2u << 24, setup, 8, &h->td[n + 1]);
    n++;
    if (len) {
        fill(&h->td[n], cc_unused | no_irq | 3u << 24 | (in ? 2u : 1u) << 19 | round,
             data, len, &h->td[n + 1]);
        n++;
    }
    fill(&h->td[n], cc_unused | no_irq | 3u << 24 | (in && len ? 1u : 2u) << 19,
         0, 0, &h->td[n + 1]);
    n++;

    h->ctrl.head = le32(phys(&h->td[0]));
    h->ctrl.tail = le32(phys(&h->td[n]));
    barrier();
    h->ctrl.info = le32((uint32_t)addr | (low ? 1u << 13 : 0) | (uint32_t)mps << 16);
    wr(h, CMDSTATUS, 2);                              /* control list filled */

    for (i = 0; i < 500; i++) {
        uint32_t head = le32(*(volatile uint32_t *)&h->ctrl.head);

        if ((head & 1) || (head & ~0xfu) == phys(&h->td[n]))
            break;
        delay(1);
    }
    if (i == 500 || (le32(*(volatile uint32_t *)&h->ctrl.head) & 1))
        return -1;
    return 0;
}

static void queue_report(struct kbd *k)
{
    struct td *now = &k->td[k->cur], *tail = &k->td[k->cur ^ 1];

    /* round, IN, no done interrupt, toggle carried in the ED */
    fill(now, 0xfu << 28 | 7u << 21 | 2u << 19 | 1u << 18, k->report, 8, tail);
    barrier();
    k->ed.tail = le32(phys(tail));
    barrier();
}

static void add_keyboard(struct hc *h, int addr, int low, int ep, int mps)
{
    struct kbd *k;
    struct hcca *hcca = &hccas[h - hcs];

    if (nkbd == MAX_KBD)
        return;
    k = &kbds[nkbd++];
    k->ed.info = le32((uint32_t)addr | (uint32_t)ep << 7 | (low ? 1u << 13 : 0) |
                      (uint32_t)mps << 16);
    k->ed.head = k->ed.tail = le32(phys(&k->td[0]));
    k->ed.next = hcca->table[0];                      /* chain earlier ones */
    queue_report(k);
    for (int i = 0; i < 32; i++)
        hcca->table[i] = le32(phys(&k->ed));
    barrier();
    con_puts("usb: keyboard ready\n");
}

static void enumerate(struct hc *h, int low, int depth);

static void hub(struct hc *h, int addr, int low, int mps, int depth)
{
    int ports, p, i;

    if (control(h, addr, low, mps, 0xa0, 6, 0x2900, 0, 8))
        return;
    ports = data[2];
    con_puts("usb: hub, ports "); con_hex(ports); con_putc('\n');
    for (p = 1; p <= ports; p++)
        control(h, addr, low, mps, 0x23, 3, 8, p, 0);         /* port power */
    delay(200);
    for (p = 1; p <= ports; p++) {
        if (control(h, addr, low, mps, 0xa3, 0, 0, p, 4) || !(data[0] & 1))
            continue;
        control(h, addr, low, mps, 0x23, 3, 4, p, 0);         /* port reset */
        for (i = 0; i < 50; i++) {
            delay(10);
            if (!control(h, addr, low, mps, 0xa3, 0, 0, p, 4) && (data[2] & 0x10))
                break;
        }
        control(h, addr, low, mps, 0x23, 1, 20, p, 0);        /* clear change */
        delay(20);
        if (control(h, addr, low, mps, 0xa3, 0, 0, p, 4) || !(data[0] & 2))
            continue;
        enumerate(h, (data[1] >> 1) & 1, depth + 1);
    }
}

/* Set up the one device currently answering at address 0. */
static void enumerate(struct hc *h, int low, int depth)
{
    int addr, mps, class, total, i, iface = -1, config;

    if (control(h, 0, low, 8, 0x80, 6, 0x0100, 0, 8)) {
        con_puts("usb: device does not answer\n");
        return;
    }
    mps = data[7];
    class = data[4];
    addr = h->next_addr;
    if (control(h, 0, low, mps, 0, 5, addr, 0, 0))
        return;
    h->next_addr++;
    delay(10);

    if (control(h, addr, low, mps, 0x80, 6, 0x0200, 0, 9))
        return;
    total = data[2] | data[3] << 8;
    if (total > (int)sizeof data)
        total = sizeof data;
    if (control(h, addr, low, mps, 0x80, 6, 0x0200, 0, total))
        return;
    config = data[5];

    /* find a boot keyboard interface and its interrupt IN endpoint */
    int ep = 0, epmps = 8;
    for (i = 0; i + 2 <= total && data[i] >= 2; i += data[i]) {
        if (data[i + 1] == 4 && i + 8 <= total) {             /* interface */
            if (ep)
                break;
            iface = data[i + 5] == 3 && data[i + 6] == 1 && data[i + 7] == 1
                        ? data[i + 2] : -1;
        } else if (data[i + 1] == 5 && i + 6 <= total && iface >= 0 &&
                   (data[i + 2] & 0x80) && (data[i + 3] & 3) == 3) {
            ep = data[i + 2] & 15;
            epmps = data[i + 4];
            break;
        }
    }
    if (control(h, addr, low, mps, 0, 9, config, 0, 0))
        return;
    if (class == 9) {
        if (depth < 3)
            hub(h, addr, low, mps, depth);
    } else if (ep) {
        control(h, addr, low, mps, 0x21, 0x0b, 0, iface, 0);  /* boot protocol */
        control(h, addr, low, mps, 0x21, 0x0a, 0, iface, 0);  /* report on change */
        add_keyboard(h, addr, low, ep, epmps);
    }
}

static void start(struct hc *h, struct hcca *hcca)
{
    uint32_t interval = rd(h, FMINTERVAL);
    int i, ports;

    wr(h, INTDISABLE, 0xffffffff);
    wr(h, CMDSTATUS, 1);                                      /* reset */
    for (i = 0; i < 100 && (rd(h, CMDSTATUS) & 1); i++)
        delay(1);
    if ((interval & 0x3fff) == 0)
        interval = 0x27782edf;
    h->ctrl.info = le32(1u << 14);
    wr(h, HCCA, phys(hcca));
    wr(h, CTRLHEAD, phys(&h->ctrl));
    wr(h, CTRLCUR, 0);
    wr(h, BULKHEAD, 0);
    wr(h, FMINTERVAL, interval);
    wr(h, PERIODICSTART, 0x2a2f);
    wr(h, CONTROL, 0x80 | 0x10 | 0x04);       /* operational, control, periodic */
    h->next_addr = 1;

    ports = rd(h, RHA) & 0xff;
    wr(h, RHSTATUS, 1u << 16);                                /* global power */
    for (i = 0; i < ports && i < 15; i++)
        wr(h, PORT + i, 0x100);
    delay(200);
    for (i = 0; i < ports && i < 15; i++) {
        uint32_t s = rd(h, PORT + i);

        if (!(s & 1))
            continue;
        wr(h, PORT + i, 0x10);                                /* reset */
        for (int t = 0; t < 100 && !(rd(h, PORT + i) & (1u << 20)); t++)
            delay(1);
        wr(h, PORT + i, 1u << 20);
        delay(20);
        s = rd(h, PORT + i);
        if (s & 2)
            enumerate(h, (s >> 9) & 1, 0);
    }
}

int usb_init(const uint32_t *bases, int count, uint32_t timebase_hz)
{
    tb_per_ms = timebase_hz / 1000;
    for (int i = 0; i < count && nhc < MAX_HC; i++) {
        struct hc *h = &hcs[nhc];

        h->reg = (volatile uint32_t *)(uintptr_t)bases[i];
        con_puts("usb: controller at "); con_hex(bases[i]); con_putc('\n');
        con_puts("usb: OHCI revision "); con_hex(rd(h, REVISION)); con_putc('\n');
        start(h, &hccas[nhc]);
        nhc++;
    }
    return nkbd;
}

static void key(int code, int shift)
{
    static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\#;'`,./";
    static const char upper[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|~:\"~<>?";
    char c;

    if (code >= 4 && code < 4 + (int)sizeof plain - 1)
        c = (shift ? upper : plain)[code - 4];
    else if (code == 0x58)                                    /* keypad enter */
        c = '\n';
    else
        return;
    if (qhead - qtail < sizeof queue)
        queue[qhead++ % sizeof queue] = c;
}

static void poll(struct kbd *k)
{
    uint32_t head, info;

    if (k->dead)
        return;
    head = le32(*(volatile uint32_t *)&k->ed.head);
    if (head & 1) {                       /* halted, e.g. unplugged */
        k->dead = 1;
        return;
    }
    if ((head & ~0xfu) != le32(k->ed.tail))
        return;                           /* nothing new */
    barrier();
    info = le32(*(volatile uint32_t *)&k->td[k->cur].info);
    if (!(info >> 28)) {
        for (int i = 2; i < 8; i++) {
            int code = k->report[i], held = 0;

            for (int j = 2; j < 8; j++)
                held |= k->prev[j] == code;
            if (code > 3 && !held)
                key(code, k->report[0] & 0x22);
        }
        for (int i = 0; i < 8; i++)
            k->prev[i] = k->report[i];
    }
    k->cur ^= 1;
    queue_report(k);
}

int usb_getc(void)
{
    for (int i = 0; i < nkbd; i++)
        poll(&kbds[i]);
    for (int i = 0; i < nhc; i++)
        wr(&hcs[i], INTSTATUS, rd(&hcs[i], INTSTATUS));
    return qhead == qtail ? -1 : queue[qtail++ % sizeof queue];
}
