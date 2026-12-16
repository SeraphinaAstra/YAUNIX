#ifndef YAUNIX_PPC_USB_H
#define YAUNIX_PPC_USB_H
#include <stdint.h>

/* Polled OHCI driver for boot-protocol keyboards, directly or behind hubs.
 * bases are the controllers' MMIO addresses, already mapped uncached.
 * Returns the number of keyboards found. */
int usb_init(const uint32_t *bases, int count, uint32_t timebase_hz);
int usb_getc(void);               /* -1 if no key is waiting */

#endif
