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

- Every address space (`struct aspace`) has a context number. Context 0 is the
  kernel's; user spaces get 1, 2, ... and a context is never handed out twice.
  The VSID of segment `s` in context `c` is `c * 16 + s`, so the kernel's
  segments `0xc`-`0xf` keep VSID = segment number (`boot/mmu.S`). Segment
  registers have Ks = 0, Kp = 1. `aspace_activate()` loads SR0-SR11 (user
  segments); SR12-SR15 never change.
- Page rights (PP bits): user writable `10`, user read-only `11`, kernel
  writable `00`, kernel read-only `11`. Kernel pages must not be `10`: with
  Kp = 1 that would let user mode write them. The kernel BATs have only `Vs`
  set, so user mode cannot use them either.
- The truth is a **software table**, one per address space: two levels,
  1024 x 1024 x 4 KiB, each entry a physical page address plus `present`,
  `write`, `nocache` and `user` flags. The kernel space maps
  `0xf0000000-0xf7ffffff`; a user space maps `0x00010000-0xbfffffff` (the first
  64 KB are never mapped, so NULL faults). `VM_USER` is implied in a user space
  and refused in the kernel's.
- `aspace_unmap` and `aspace_protect` never free frames. `aspace_destroy` does:
  it scrubs the hashed table for the context (a scan of all entries), flushes
  the TLB, gives back every frame still mapped plus the tables, and frees the
  structure. A user space owns its frames; do not map one frame into two user
  spaces.
- The CPU walks the **hashed table** (HTAB, 256 KB, 4096 groups of 8 entries). It
  is only a cache. A miss raises DSI (0x300) or ISI (0x400); `vm_fault()` copies
  the entry across and the access is retried. Any entry may be evicted at any
  time, so a full group is no error.
- `aspace_map`, `aspace_unmap` and `aspace_protect` change the software table
  and drop the hashed entry and the TLB entry (`tlbie`), so rights change at
  once. `vm_map`, `vm_unmap`, `vm_protect` and `vm_resolve` are the same calls on
  the kernel's space.
- `vm_fault()` takes addresses below `0xc0000000` from the current user space
  (the one last passed to `aspace_activate`) and the rest from the kernel's, and
  repairs a fault only if that space has a matching mapping.
- `vm_fault_hook` lets a client repair a fault first (map a page on demand,
  lift write protection). The self-test uses it for both.

## Exceptions

A vector stub (`trap.c`) jumps to `exc_common` (`exc.S`) with translation off.
It saves every register in a `struct trapframe` on a dedicated exception stack
(its physical top is in SPRG0), turns translation on and calls `exc_dispatch`.
Faults that `vm_fault` repairs return and resume. A fault from user mode
(`SRR1` PR set) that it cannot repair kills the process (`proc_fault`); a fault
from user mode at a kernel address is never offered to `vm_fault`, since the
page may exist but user mode may not touch it. Anything else prints the crash
dump. There is one exception stack and no nesting: a fault inside a handler is
a crash.

## Not done yet

- Loading real programs into a user space (M1 step 5).
- Recycling contexts (a counter hands out 2^20 of them; nothing reuses one yet).
- Uncached mappings through `vm_map` for the framebuffer and USB; guard pages.
- Growable kernel heap on top of the page allocator.
- RAM above 768 MB; reserved regions from the device tree.
- No-execute rights (the segment N bit only works per segment).
