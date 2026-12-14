# Progress

Last updated: 2026-12-14

## Status

| Feature | QEMU (`mac99`) | Real eMac G4 |
|---|---|---|
| Boot through Open Firmware, prompt, keyboard | works | works (netboot) |
| `takeover`: own BATs, framebuffer text, exception dump | works | works (8-bit framebuffer) |
| `mem`: kernel heap test | works | **not tested** |

## Log

- **Milestone 1:** ELF boots via Open Firmware; `help`, `ver`, `exit`.
- **Milestone 2:** MMU takeover, framebuffer console using yanix's font,
  exception vectors with a register dump.
- **Milestone 3:** `kmalloc`/`kfree` on yanix's linked-list allocator. Fixed a
  null pointer dereference when the heap was full.

## Porting state of yanix

First PowerPC syntax check of the 67 C files outside `arch/`: 22 passed, 45 did
not (44 on a conflicting `strchr` declaration, 1 on a missing `OS_NAME`). Passing
a syntax check does not mean a file works, and later errors may be hidden.
Actually linked into the kernel so far: `drivers/video/font.c`, `mm/linkedlist.c`.

## PCC

Not started. Upstream is cloned next to this repository, unmodified. Its
PowerPC backend has not been tested.

## Known limits

- Assumes virtual == physical for the kernel and framebuffer.
- Only the first 256 MB of RAM is mapped.
- After `takeover` there is no keyboard; it ends in a deliberate trap.
- The console clears the screen when full instead of scrolling.
- Booting the ELF from a CD image in QEMU's OpenBIOS does not work.
