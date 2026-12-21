/* Where things live. Plain macros only: the linker scripts and assembly
 * include this file too. See docs/VM.md. */
#ifndef YAUNIX_PPC_LAYOUT_H
#define YAUNIX_PPC_LAYOUT_H

#define BOOT_PHYS     0x01000000   /* the firmware loads the boot image here */
#define KERNEL_PHYS   0x01010000   /* the kernel image follows the boot stage */
#define BOOT_RESERVE  (KERNEL_PHYS - BOOT_PHYS)

#define KERNEL_BASE   0xc0000000   /* kernel address = physical address + this */
#define KERNEL_VIRT   (KERNEL_BASE + KERNEL_PHYS)
#define DTB_RESERVE   0x40000      /* space for the firmware tree copy (256 KB) */
#define LOWMEM_MAX    0x30000000   /* RAM below this is mapped by BATs (768 MB) */

#ifndef __ASSEMBLER__
#include <stdint.h>

static inline void *phys_to_virt(uint32_t p) { return (void *)(uintptr_t)(p + KERNEL_BASE); }
static inline uint32_t virt_to_phys(const void *v) { return (uint32_t)(uintptr_t)v - KERNEL_BASE; }
#endif

#endif
