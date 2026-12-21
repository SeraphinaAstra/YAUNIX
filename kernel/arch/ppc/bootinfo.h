/* What the boot stage (which still talks to Open Firmware) tells the kernel. */
#ifndef YAUNIX_PPC_BOOTINFO_H
#define YAUNIX_PPC_BOOTINFO_H
#include <stdint.h>
#include "fb.h"
#include "pmm.h"

#define BOOT_MAGIC    0x59415558u      /* "YAUX" */
#define BOOT_MAX_RAM  8
#define BOOT_MAX_USB  4

struct bootinfo {
    uint32_t magic;
    uint32_t kernel_phys, kernel_end;  /* the kernel image with its .bss */
    uint32_t nram;
    struct memregion ram[BOOT_MAX_RAM];
    struct fbinfo fb;
    uint32_t nusb;
    uint32_t usb[BOOT_MAX_USB];        /* OHCI register blocks, physical */
    uint32_t timebase_hz;
    uint32_t fdt_phys, fdt_size;       /* flattened device tree; 0 if none */
    char msg[512];                     /* what the boot stage had to say */
};

#endif
