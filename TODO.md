# TODO

The plan is in [ROADMAP.md](ROADMAP.md); start with its Milestones. This file is
the short list for the current one.

## Now: M1, the first user program

- [x] Spec: [docs/USER.md](docs/USER.md) (memory layout, syscall ABI, RAM disk
      format, user faults, order of work). Follow its section 10
- [x] Per-process address space: segment registers and user VSIDs, and one
      software page table per space (`struct aspace` in `vm.c`; kernel pages
      now PP `00`/`11`). Not seen on the eMac yet
- [ ] `vfs.c` open: the trailing-slash test `newpath[strlen(newpath)]` is always
      NUL (should be `strlen - 1`); found by reading while fixing a double free
- [ ] Fuzz model: add `brk` with step 6, and processes and interrupts at M2/M5
- [ ] Recycle address-space contexts (a counter hands out 2^20; none is reused)
- [x] User mode entry and exit (`rfi` with PR set), the `sc` vector and a
      dispatch table with `exit` (`usermode.S`, `proc.c`, `syscall.c`). Not seen
      on the eMac yet
- [x] A user fault kills the process instead of the kernel (`proc_fault`; status
      `0x80 | vector >> 8`). Not seen on the eMac yet: check that user mode
      really cannot touch kernel RAM (BATs without `Vp`) there
- [x] Safe copy to and from user memory (`uaccess.c`: check every page, then
      copy through the kernel's mapping; see docs/USER.md section 4)
- [x] `write` (fd 1 and 2, to the screen and the log) and `read` (fd 0, polled).
      `read` is only tested for its errors so far; the keys come in step 5
- [x] ELF32 big-endian loader from the RAM filesystem, and the initial stack
      (`core/elf.c`, `core/exec.c`; `run path [args]`)
- [x] RAM disk: a `cpio` reader mounted in the RAM filesystem (embedded in the
      image until the loader split)
- [ ] Syscall `brk` (step 6)
- [x] A tiny freestanding `init` built with clang, in the RAM disk
- [x] Tests: the QEMU boot test runs `init` and checks its output; a fault test

## Soon, can be done in any order

- [ ] Boot chain split (M2): loader, kernel, initrd as separate files
- [ ] Serial console for QEMU `mac99`, so headless runs and CI work
- [ ] Phase 1 leftovers: map the framebuffer and USB with `vm_map` and drop their
      BATs, growable heap, guard pages, RAM above 768 MB

## Waiting on others

- [ ] mlibc PowerPC port: the pull request is open upstream, [managarm/mlibc#2025](https://github.com/managarm/mlibc/pull/2025).
      Until it is merged, use the fork `SeraphinaAstra/mlibc-ppc`, branch
      `ppc-upstream`. Nothing in the kernel depends on it before M3, so this
      blocks nothing. Changes the reviewers ask for go on that branch.

## Can start early, on the PC

- [ ] Test PCC's PowerPC backend in cross mode (Phase 11)

## Fix when touched

- [ ] Console scrolling
- [ ] USB key repeat and hot-plug
