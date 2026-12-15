# TODO

The full plan is in [ROADMAP.md](ROADMAP.md). This file is the short list.

## Next

- [ ] Real `printk` formatting and `panic` with a backtrace
- [ ] Own kernel headers, so the kernel no longer needs `sysroot/`
- [ ] One top-level PowerPC Makefile
- [ ] Copy the device tree; read the memory map
- [ ] Physical page allocator

## Then

- [ ] Hashed page table and higher-half kernel
- [ ] Full exception entry, decrementer tick, interrupt controller
- [ ] Context switch and scheduler

## Can start early, on the PC

- [ ] A PowerPC skeleton for mlibc, using its m68k port as the model
- [ ] Test PCC's PowerPC backend in cross mode

## Fix when touched

- [ ] `vfs_open` allocation size (see [docs/YANIX.md](docs/YANIX.md))
- [ ] Console scrolling
- [ ] USB key repeat and hot-plug
