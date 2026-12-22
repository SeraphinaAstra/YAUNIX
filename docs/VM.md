# Memory layout and virtual memory

## Image

`build/yaunix.elf` is one file with two programs in it:

- The **boot stage** (`kernel/arch/ppc/boot/`, plus `of.c` and `of_tree.c`) runs
  at its physical address, `BOOT_PHYS`, with the firmware's MMU setup. It is the
  only code that talks to Open Firmware. It collects RAM, framebuffer, USB
  controllers, timebase and a copy of the device tree into a `struct bootinfo`,
  then calls `mmu_enter` and never comes back.
- The **kernel** (everything else) is linked at `KERNEL_BASE + physical` and
  carried inside the image as a blob at `KERNEL_PHYS`. Its `.bss` and a buffer
  for the device tree copy are part of the image's memory range, so the
  firmware has already given them to us. (Claiming memory behind the image
  failed on the eMac.)

All addresses are in `kernel/arch/ppc/layout.h`.

## Address space

| Virtual | What | How |
|---|---|---|
| `0x00000000-0x00000fff` | exception vectors (physical 0 seen through the window below) | |
| `0xc0000000-0xefffffff` | RAM, up to 768 MB, at physical + `KERNEL_BASE` | one 256 MB BAT per block (1 to 3 of them) |
| `0xf0000000-0xf7ffffff` | `VM_BASE`..`VM_END`: pages mapped with `vm_map` | page tables |
| framebuffer's 256 MB segment | the screen, identity mapped, uncached | data BAT 3 |
| USB controllers' 256 MB segment | OHCI registers, identity mapped, uncached | data BAT 2 (set in `usb_start`) |

The BATs for the framebuffer and USB are temporary. Once the page tables are
the only mapping for device registers, those BATs go away.

RAM above 768 MB is not used yet.

## Page tables

- Kernel segments `0xc`-`0xf` use VSID = segment number (`boot/mmu.S`), Ks = 0,
  Kp = 1 (so user mappings can be made read-only for user code later).
- The truth is a **software table**: two levels, 1024 x 1024 x 4 KiB, each entry
  a physical page address plus `present`, `write` and `nocache` flags.
- The CPU walks the **hashed table** (HTAB, 256 KB, 4096 groups of 8 entries). It
  is only a cache. A miss raises DSI (0x300) or ISI (0x400); `vm_fault()` copies
  the entry across and the access is retried. Any entry may be evicted at any
  time, so a full group is no error.
- `vm_map`, `vm_unmap`, `vm_protect` change the software table and drop the
  hashed entry and the TLB entry (`tlbie`), so rights change at once.
- `vm_fault_hook` lets a client repair a fault first (map a page on demand,
  lift write protection). The self-test uses it for both.

## Exceptions

A vector stub (`trap.c`) jumps to `exc_common` (`exc.S`) with translation off.
It saves every register in a `struct trapframe` on a dedicated exception stack
(its physical top is in SPRG0), turns translation on and calls `exc_dispatch`.
Faults that `vm_fault` repairs return and resume; anything else prints the crash
dump. There is one exception stack and no nesting: a fault inside a handler is
a crash.

## Not done yet

- Per-process segment registers and address spaces (milestone M1).
- Uncached mappings through `vm_map` for the framebuffer and USB; guard pages.
- Growable kernel heap on top of the page allocator.
- RAM above 768 MB; reserved regions from the device tree.
- No-execute rights (the segment N bit only works per segment).
