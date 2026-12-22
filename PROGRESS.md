# Progress

Last updated: 2026-12-21. The plan is in [ROADMAP.md](ROADMAP.md).

## Status

| Feature | QEMU (`mac99`) | Real eMac G4 |
|---|---|---|
| Boot stage, then kernel at 0xc0000000 (BATs), framebuffer text | works | works (8-bit framebuffer) |
| `mem`: kernel heap test | works | works |
| `ls`, `cat`: RAM filesystem on yanix's VFS | works | works |
| Prompt with our own USB keyboard driver | works (also behind a hub) | works (Apple aluminium keyboard, whose built-in hub shows 3 ports, on the controller at 0x80081000) |
| `test`, `dmesg`, `panic`, `crash` with symbol backtraces | works | boot, `test`, `mem`, `dmesg`, `ls` work after the higher-half change; `crash` and `panic` not retried |
| Memory map and page allocator (RAM below 768 MB) | works (256 and 768 MB) | works (256 MB, 60376 free pages) |
| Device tree copy (FDT blob, `dt`) | works (30 KB) | fixed, not yet seen working (first try: `claim` refused) |
| Hashed page table, DSI/ISI refill, `vm_map`/`unmap`/`protect`, `test` | works | not tried |
| Address spaces (`struct aspace`, per-context VSIDs, kernel pages PP `00`/`11`), `test` | works (256 and 768 MB) | not tried |
| User mode: hand-written programs enter with `rfi`, `sc` and `exit`, return to the prompt, `test` | works (256 and 768 MB) | not tried |
| User faults kill the process: NULL store, illegal and privileged instructions, jumps and reads of kernel memory, write to read-only; the prompt survives | works (256 and 768 MB) | not tried |

No userland or native compiler yet. A PowerPC port of mlibc exists and is under
review upstream ([managarm/mlibc#2025](https://github.com/managarm/mlibc/pull/2025)); the kernel does not use it yet.
PCC is cloned next to this repository, unmodified; its PowerPC backend has not
been tested.

## Log

- **Milestone 1:** ELF boots via Open Firmware; `help`, `ver`, `exit`.
- **Milestone 2:** MMU takeover, framebuffer console using yanix's font,
  exception vectors with a register dump.
- **Milestone 3:** `kmalloc`/`kfree` on yanix's linked-list allocator. Fixed a
  null pointer dereference when the heap was full.
- **Milestone 4:** yanix's VFS tree and path lookup, with built-in read-only
  files.
- **Milestone 5:** polled OHCI and USB keyboard driver; the prompt keeps working
  after `takeover`.
- **Milestone 6:** `printk` with formatting, levels and a log buffer; `panic`,
  `assert` and backtraces with function names.
- **Milestone 7:** memory map from the firmware and a physical page allocator.
  Fixed a crash with more than 256 MB: the heap, claimed from the firmware,
  could land outside the mapped RAM. It is now part of the kernel image.
- **Milestone 8:** source tree reorganised, newlib headers replaced by our own,
  QEMU boot tests and CI. `takeover` and `test` also pass on the eMac.
- **Milestone 9:** boot stage and kernel proper. The kernel runs at
  `0xc0000000` plus its physical address, RAM up to 768 MB is mapped by BATs,
  and `takeover` is gone: the kernel always owns the MMU and screen. The
  firmware's device tree is copied into a standard FDT blob.
- **Milestone 10:** exception entry that saves every register and returns, a
  software page table with the hashed page table as its cache, filled by the
  DSI/ISI handler, and `vm_map`, `vm_unmap`, `vm_protect`. The self-test maps,
  faults on, protects and unmaps pages and checks nothing leaks. Details in
  [docs/VM.md](docs/VM.md).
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
- USB: keyboards only (a mouse on the same machine is ignored), no hot-plug, no
  key repeat, US layout.
- The console clears the screen when full instead of scrolling.
- Booting the ELF from a CD image in QEMU's OpenBIOS does not work.
