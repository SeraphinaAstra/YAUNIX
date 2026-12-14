# TODO

## Next

- [ ] Fix the header clashes (`strchr`) so yanix code compiles for PowerPC
- [ ] Bring up the virtual filesystem with a RAM disk (`ls`, `cat`)
- [ ] Read the memory map from the device tree; page allocator
- [ ] Timer (decrementer) interrupt

## Then

- [ ] Page tables and segment registers
- [ ] Context switching, scheduler, system calls, user mode
- [ ] ELF loader for big-endian PowerPC
- [ ] USB (OHCI) keyboard, needed to type after `takeover`
- [ ] Disk (ATA) and ext2, with byte swapping
- [ ] Network

## Self-hosting

- [ ] Test PCC's PowerPC backend: structs, varargs, function pointers, floats
- [ ] Fork PCC and fix what fails
- [ ] Choose an assembler and linker that can run on YAUNIX
- [ ] Build userland, then the kernel, with PCC, on the eMac

## Recovery

- [ ] Rescue shell and tools in a RAM disk inside the kernel image
- [ ] Keep a known-good kernel bootable from Open Firmware

## Cleanup

- [ ] Remove x86 code as PowerPC replaces it
- [ ] Scroll the console

## Inherited from yanix

- [ ] Rework threading (each thread needs its own stack)
- [ ] Paging does not guarantee contiguous physical memory for page tables
- [ ] Rename vector "copy" to "duplicate"
- [ ] Rewrite or finish the ext2 driver
