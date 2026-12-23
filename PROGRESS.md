# Progress

Last updated: 2026-12-22. The plan is in [ROADMAP.md](ROADMAP.md); the short list
for the current milestone is in [TODO.md](TODO.md).

## Where we are

| Milestone | State |
|---|---|
| **M0** netboots on the eMac, higher-half kernel, memory, USB keyboard | done |
| **M1** the first user program | in progress: steps 1 to 5 of 7 (spec: [docs/USER.md](docs/USER.md), section 10) |
| **M2** boot chain split (loader and kernel as separate files) | not started |
| **M3** many processes, C programs (mlibc) | not started |
| **M4** a shell | not started |
| **M5** preemptive and protected | not started |

M1 steps: (1) address spaces, done; (2) enter and leave user mode, done;
(3) user faults, done; (4) copy to and from user memory, `write`, `read`, done;
(5) ELF loader, RAM disk, `run`, the `user/` programs, done; (6) `brk`; (7) docs.

## Status

| Feature | QEMU (`mac99`) | Real eMac G4 |
|---|---|---|
| Boot stage, then kernel at 0xc0000000 (BATs), framebuffer text | works | works (8-bit framebuffer) |
| `mem`: kernel heap test | works | works |
| `ls`, `cat`: RAM filesystem on yanix's VFS | works | works |
| Prompt with our own USB keyboard driver | works (also behind a hub) | works (Apple aluminium keyboard, whose built-in hub shows 3 ports, on the controller at 0x80081000) |
| `test`, `dmesg`, `panic`, `crash` with symbol backtraces | works | boot, `test`, `mem`, `dmesg`, `ls` work after the higher-half change; `crash` and `panic` not retried |
| Memory map and page allocator (RAM below 768 MB) | works (256 and 768 MB) | works (256 MB, 60376 free pages) |
| Device tree copy (FDT blob, `dt`) | works (30 KB) | works (confirmed 2026-12-21, after moving the buffer inside the image) |
| Hashed page table, DSI/ISI refill, `vm_map`/`unmap`/`protect`, `test` | works | not tried |
| Address spaces (`struct aspace`, per-context VSIDs, kernel pages PP `00`/`11`), `test` | works (256 and 768 MB) | not tried |
| User mode: hand-written programs enter with `rfi`, `sc` and `exit`, return to the prompt, `test` | works (256 and 768 MB) | not tried |
| User faults kill the process: NULL store, illegal and privileged instructions, jumps and reads of kernel memory, write to read-only; the prompt survives | works (256 and 768 MB) | not tried |
| Safe copy to and from user memory; `write` (screen and log) and `read` (errors only so far) | works (256 and 768 MB) | not tried |
| RAM disk (cpio `newc`, built by `tools/mkinitrd.py`, linked into the kernel image) mounted in the RAM filesystem; ELF32 loader; `run /init`, `/bin/fault`, `/bin/badptr`, `/bin/illegal` | works (256 and 768 MB) | not tried |

Everything from the hashed page table on has only been run in QEMU. The first
real-hardware test of user mode is now possible (`run /init`). The thing
to check there is that user mode cannot reach kernel RAM through the BATs.

No userland or native compiler yet. A PowerPC port of mlibc exists and is under
review upstream ([managarm/mlibc#2025](https://github.com/managarm/mlibc/pull/2025)); the kernel does not use it yet.
PCC is cloned next to this repository, unmodified; its PowerPC backend has not
been tested.

## Log

Before the M1 to M5 roadmap the work went in numbered stages. They are given
here by date, newest last, so they do not clash with the milestones.

- **2026-12-13:** boots via Open Firmware with a minimal prompt (`help`, `ver`,
  `exit`).
- **2026-12-14:** MMU takeover, framebuffer console using yanix's font,
  exception vectors with a register dump. `kmalloc`/`kfree` on yanix's
  linked-list allocator (fixed a null pointer dereference when the heap was
  full). yanix's VFS tree and path lookup, with built-in read-only files.
  Polled OHCI and USB keyboard driver; the prompt keeps working after
  `takeover`.
- **2026-12-15:** the keyboard works on the real eMac once firmware quiesce is
  skipped. `printk` with formatting, levels and a log buffer; `panic`, `assert`
  and backtraces with function names. New roadmap towards a full UNIX.
- **2026-12-16:** memory map from the firmware and a physical page allocator.
  Fixed a crash with more than 256 MB: the heap, claimed from the firmware,
  could land outside the mapped RAM. It is now part of the kernel image. Source
  tree reorganised, newlib headers replaced by our own, QEMU boot tests and CI.
- **2026-12-20:** boot stage and kernel proper. The kernel runs at
  `0xc0000000` plus its physical address, RAM up to 768 MB is mapped by BATs,
  and `takeover` is gone: the kernel always owns the MMU and screen. The
  firmware's device tree is copied into a standard FDT blob.
- **2026-12-21:** exception entry that saves every register and returns, a
  software page table with the hashed page table as its cache, filled by the
  DSI/ISI handler, and `vm_map`, `vm_unmap`, `vm_protect`. The self-test maps,
  faults on, protects and unmaps pages and checks nothing leaks. Details in
  [docs/VM.md](docs/VM.md). Roadmap restructured into milestones M1 to M5.
- **2026-12-22 (M1):** M1 spec ([docs/USER.md](docs/USER.md)). Address spaces:
  `vm.c` generalised into `struct aspace` with a context and VSIDs per space,
  and kernel pages fixed to PP `00`/`11` so user mode cannot write them. User
  mode: entry with `rfi`, the `sc` vector and a syscall table with `exit`, a
  process structure, `proc_finish` returning to the prompt. User faults kill the
  process instead of the kernel. Safe copy to and from user memory, and the
  `write` and `read` system calls.
- **2026-12-23 (M1):** Verification before step 5. The self-tests share one
  `FAIL_IF` macro. New `fuzz` command ([docs/FUZZ.md](docs/FUZZ.md)): two user
  spaces against a shadow table, uaccess, the system call entry, and random user
  programs after which the kernel's registers, BATs, vectors and text must be
  unchanged. It found nothing in steps 1 to 4 (seeds 1, 9, 777 and 4242, up to
  scale 12), and its first version missed a deliberately planted uaccess bug
  until ranges were biased to page boundaries. `clang --analyze` found a double
  free in `vfs.c` (fixed).
- **2026-12-23 (M1 step 5):** The RAM disk and the first real programs. `cpio`
  reader (`fs/initrd.c`), `tools/mkinitrd.py`, the archive linked into the kernel
  image, an ELF32 loader (`core/elf.c`) with the System V initial stack
  (`core/exec.c`), and the `run` command. `user/` holds `crt0.S`, a linker script
  and `init`, `fault`, `badptr` and `illegal`, built soft-float with no libc. The
  boot test types a line into `/init` through the monitor and checks that it is
  echoed, then kills three programs in the three ways. `ls`/`cat` now show the
  RAM disk's files instead of two built-in ones.
- **Side project:** the mlibc PowerPC port, developed in a separate fork. Pull
  request opened upstream on 2026-12-20.

## Real hardware notes

- Apple's firmware refused `claim` for memory just behind the loaded image
  (it returned 0), so the device tree copy lives in a buffer inside the image's
  own memory range.

- The old `takeover` asked firmware to quiesce its devices first. On the eMac that
  left the USB controller unresponsive (machine check on its first register
  read). Skipping the call fixed it, and the boot stage no longer makes it.

## Code from yanix

Built into the kernel: `drivers/font.c`, `mm/linkedlist.c`, `fs/vfs.c` and
`lib/string.c`, plus some headers. Everything else from yanix is in
`reference/yanix/` and is **not** ported, including file descriptors, writing
and ext2. Details and verdicts are in [docs/YANIX.md](docs/YANIX.md).

## Known limits

- The framebuffer and the USB registers are still identity mapped by BATs.
- Only the first 768 MB of RAM is mapped, and only that is handed out.
- One exception stack: a fault inside an exception handler is a crash.
- One process at a time, run to completion; no scheduler, no interrupts.
- User address-space contexts are never reused (2^20 are available).
- USB: keyboards only (a mouse on the same machine is ignored), no hot-plug, no
  key repeat, US layout.
- The console clears the screen when full instead of scrolling.
- Booting the ELF from a CD image in QEMU's OpenBIOS does not work.
