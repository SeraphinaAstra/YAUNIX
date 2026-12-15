# Progress

Last updated: 2026-12-14

## Status

| Feature | QEMU (`mac99`) | Real eMac G4 |
|---|---|---|
| Boot through Open Firmware, prompt, keyboard | works | works (netboot) |
| `takeover`: own BATs, framebuffer text, exception dump | works | works (8-bit framebuffer) |
| `mem`: kernel heap test | works | works |
| `ls`, `cat`: RAM filesystem on yanix's VFS | works | works |
| Prompt after `takeover` with our own USB keyboard driver | works (also behind a hub) | works (Apple aluminium keyboard, whose built-in hub shows 3 ports, on the controller at 0x80081000) |

## Log

- **Milestone 1:** ELF boots via Open Firmware; `help`, `ver`, `exit`.
- **Milestone 2:** MMU takeover, framebuffer console using yanix's font,
  exception vectors with a register dump.
- **Milestone 3:** `kmalloc`/`kfree` on yanix's linked-list allocator. Fixed a
  null pointer dereference when the heap was full.

- **Milestone 4:** yanix's VFS tree and path lookup, with built-in read-only files.

- **Milestone 5:** polled OHCI and USB keyboard driver; the prompt keeps working
  after `takeover`.

- **Real-hardware note:** `takeover` used to ask firmware to quiesce its devices
  first. On the eMac that left the USB controller unresponsive (machine check on
  its first register read). Skipping the call fixed it; `takeover quiesce` keeps
  the old behaviour for comparison.

## Porting state of yanix

First PowerPC syntax check of the 67 C files outside `arch/`: 22 passed, 45 did
not (44 on a conflicting `strchr` declaration, 1 on a missing `OS_NAME`). Passing
a syntax check does not mean a file works, and later errors may be hidden.
After fixing header clashes, 57 of 67 pass the syntax check.
Linked into the kernel so far: `drivers/video/font.c`, `mm/linkedlist.c`,
`fs/vfs/vfs.c`, `libk/string/string.c`. Unused functions are dropped at link time,
so file descriptors, writing, and ext2 are **not** ported yet.

## PCC

Not started. Upstream is cloned next to this repository, unmodified. Its
PowerPC backend has not been tested.

## Known limits

- Assumes virtual == physical for the kernel and framebuffer.
- Only the first 256 MB of RAM is mapped.
- USB: keyboards only (a mouse on the same machine is ignored), no hot-plug, no key repeat, US layout.
- The console clears the screen when full instead of scrolling.
- Booting the ELF from a CD image in QEMU's OpenBIOS does not work.
