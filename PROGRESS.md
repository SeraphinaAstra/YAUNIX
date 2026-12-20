# Progress

Last updated: 2026-12-20. The plan is in [ROADMAP.md](ROADMAP.md).

## Status

| Feature | QEMU (`mac99`) | Real eMac G4 |
|---|---|---|
| Boot through Open Firmware, prompt, keyboard | works | works (netboot) |
| `takeover`: own BATs, framebuffer text, exception dump | works | works (8-bit framebuffer) |
| `mem`: kernel heap test | works | works |
| `ls`, `cat`: RAM filesystem on yanix's VFS | works | works |
| Prompt after `takeover` with our own USB keyboard driver | works (also behind a hub) | works (Apple aluminium keyboard, whose built-in hub shows 3 ports, on the controller at 0x80081000) |
| `test`, `dmesg`, `panic`, `crash` with symbol backtraces | works, before and after `takeover` | `test` and `crash` work; `dmesg` and `panic` not yet tried |
| Memory map and page allocator after `takeover` | works (256 and 768 MB) | works (256 MB, 60395 free pages) |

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
- **Side project:** the mlibc PowerPC port, developed in a separate fork. Pull
  request opened upstream on 2026-12-20.

## Real hardware notes

- `takeover` used to ask firmware to quiesce its devices first. On the eMac that
  left the USB controller unresponsive (machine check on its first register
  read). Skipping the call fixed it; `takeover quiesce` keeps the old behaviour
  for comparison.

## Code from yanix

Built into the kernel: `drivers/font.c`, `mm/linkedlist.c`, `fs/vfs.c` and
`lib/string.c`, plus some headers. Everything else from yanix is in
`reference/yanix/` and is **not** ported, including file descriptors, writing
and ext2. Details and verdicts are in [docs/YANIX.md](docs/YANIX.md).

## Known limits

- Assumes virtual == physical for the kernel and framebuffer.
- Only the first 256 MB of RAM is mapped, and only that is handed out.
- USB: keyboards only (a mouse on the same machine is ignored), no hot-plug, no
  key repeat, US layout.
- The console clears the screen when full instead of scrolling.
- Booting the ELF from a CD image in QEMU's OpenBIOS does not work.
