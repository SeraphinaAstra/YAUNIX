# YAUNIX roadmap

YAUNIX aims to be a real UNIX for PowerPC Macs, developed on an eMac G4: a
multi-user, preemptive system with protected processes, a POSIX userland, and
the ability to rebuild all of itself on the machine.

See [TODO.md](TODO.md) for the next steps, [PROGRESS.md](PROGRESS.md) for what
works, and [docs/YANIX.md](docs/YANIX.md) for what we reuse from yanix.

## Decisions

| Area | Choice |
|---|---|
| Machine | PowerPC only, 32-bit big-endian, G4, Apple Open Firmware |
| C library | [mlibc](https://github.com/managarm/mlibc), cross-compiled with clang |
| Kernel | Monolithic; may become hybrid one day |
| Shell | mksh |
| Core utilities | Our own; toybox is the fallback |
| Filesystem | ext2, with our own write code |
| Executables | ELF |
| Toolchain on the machine | PCC, then TCC, then GCC 4.7, then newer GCC |
| Later | Package manager |

## Proposed design (change these before the code depends on them)

- One CPU.
- Kernel mapped high; each process gets its own segment registers and pages.
- 4 KiB pages through the hashed page table; BATs only for early boot and
  fixed kernel mappings.
- System calls through `sc`, with a YAUNIX ABI (not the Linux one). The numbers
  and structures live in one place, shared with mlibc's `abis/yaunix`.
- Static linking first, dynamic linking later.
- ext2 root filesystem, plus devfs and tmpfs.
- The kernel uses no libc headers except freestanding ones.

## Rules

1. Each phase ends with a test that passes in QEMU **and** on the eMac.
2. Nothing writes to a real disk until the same code has passed on disk images.
3. Keep a known-good kernel bootable. Netboot stays working forever.

---

## Phase 0: foundations (mostly done)

Done: Open Firmware boot, boot stage and kernel proper, framebuffer text, crash dump, heap,
read-only RAM filesystem, polled OHCI USB keyboard.

- [x] `printk` with real formatting, log levels and a ring buffer
- [ ] Serial or network debug output (the eMac has no easy serial port)
- [x] `panic`, `assert`, stack backtrace with symbol names
- [x] Kernel test command that runs self-tests
- [x] One top-level Makefile for PowerPC; the x86 build is gone
- [x] Our own freestanding kernel headers; the newlib sysroot is gone
- [x] Automated QEMU boot tests and CI

**Exit:** a clean build from the top, and a panic prints a readable backtrace.

## Phase 1: memory

- [x] Copy the Open Firmware device tree into our own structure (a standard FDT
      blob, made by the boot stage)
- [ ] Memory map from the device tree, including reserved regions; use all RAM
      (the first 768 MB is used today)
- [x] Physical page allocator (RAM below 768 MB, the BAT window)
- [x] Higher-half kernel, separate from the load address
- [x] Hashed page table, DSI and ISI handlers, map, unmap, protect
      (see [docs/VM.md](docs/VM.md))
- [ ] Segment registers and address-space IDs (kernel segments only so far)
- [ ] Growable kernel heap on top of the page allocator
- [ ] Uncached and guarded mappings for device registers (`vm_map` can do it;
      the framebuffer and USB still use BATs)
- [ ] Guard pages under kernel stacks

**Exit:** a test maps, faults on, protects and unmaps pages without leaks.

## Phase 2: interrupts and time

- [ ] Full exception entry and return (all registers, nested safely)
- [ ] Decrementer timer tick and monotonic clock from the timebase
- [ ] Interrupt controller (expected: OpenPIC in the Mac I/O chip; confirm in
      the device tree)
- [ ] Interrupt-driven USB keyboard, key repeat, hot-plug
- [ ] Console scrolling, cursor, ANSI escape sequences
- [ ] Real-time clock, power off and restart (through the PMU)
- [ ] Deferred work, wait queues, sleep and timeouts

**Exit:** `sleep` is accurate and typing works while the kernel is busy.

## Phase 3: processes

- [ ] Task structure, kernel stacks, context switch
- [ ] Preemptive scheduler with priorities and an idle task
- [ ] Locks: spinlock with interrupt masking, mutex, semaphore
- [ ] Kernel threads
- [ ] User mode, `sc` entry and return
- [ ] Safe copy to and from user memory
- [ ] FPU and AltiVec state saving (the kernel uses neither)
- [ ] `fork` with copy-on-write, `execve`, `exit`, `waitpid`, zombies,
      reparenting to PID 1

**Exit:** many user processes fork and exit in a loop with stable free memory.

## Phase 4: system calls and ELF

- [ ] Syscall table with one ABI header
- [ ] ELF32 big-endian loader: check every field, map with page permissions,
      zero `.bss`, flush data cache and invalidate instruction cache
- [ ] Initial stack: `argv`, `envp`, auxiliary vector
- [ ] `#!` scripts
- [ ] `mmap`, `munmap`, `mprotect`, `brk`
- [ ] Thread pointer (`r2`) and thread creation
- [ ] Futex
- [ ] A tiny freestanding `init` as the first user program

**Exit:** a clang-built static ELF runs from the RAM disk.

## Phase 5: files

- [ ] Vnode layer with reference counts, per-filesystem operations, mounts
- [ ] Open file table shared across `fork` and `dup`
- [ ] Path lookup: `.`, `..`, symlinks, working directory, permissions
- [ ] tmpfs (writable), devfs (`null`, `zero`, `random`, `tty`, `console`)
- [ ] Hard links, rename, unlink while open, timestamps
- [ ] Pipes and FIFOs with blocking and `poll`
- [ ] Initial RAM disk loaded with the kernel

**Exit:** a file test suite passes on tmpfs.

## Phase 6: mlibc

YAUNIX replaces the newlib that yanix was built on with mlibc. The PowerPC port
starts from electrorb's GameCube port, kept in a separate mlibc fork and sent
upstream as [managarm/mlibc#2025](https://github.com/managarm/mlibc/pull/2025). It is rebased on current mlibc and passes
the upstream test suite under `qemu-ppc` (static, dynamic, threads, signals,
`dlopen`). It targets baseline PowerPC: no AltiVec, and `long double` is 64-bit.

- [x] PowerPC startup, TLS, setjmp, atomics, floating point environment, loader
- [x] Threads and signals tested. `ucontext` is not implemented (it is an abort
      stub on every mlibc architecture). No AltiVec, by design
- [x] Upstream pull request opened; waiting for review. Until it is merged,
      build against the fork's `ppc-upstream` branch
- [ ] `sysdeps/yaunix` and `abis/yaunix`
- [ ] Meson cross file for clang and `lld`; compiler-rt builtins for `powerpc`
      and the C++ headers mlibc needs
- [ ] Pin one mlibc release; keep our changes as a small patch series
- [ ] Static `libc.a` first; shared library and dynamic loader later
- [ ] Headers-only install for building userland

**Exit:** `printf`, `malloc`, files, `fork`, signals and threads work from C.

mlibc is written in C++. YAUNIX cannot rebuild it until Phase 11 delivers a
modern enough GCC. Until then it is cross-built.

## Phase 7: UNIX semantics

- [ ] Signals: masks, `sigaction`, `sigreturn`, default actions, `EINTR`
- [ ] Process groups, sessions, controlling terminal
- [ ] TTY layer: termios, canonical and raw mode, job control signals
- [ ] Pseudo-terminals
- [ ] Users, groups, permission bits, setuid and setgid, `umask`
- [ ] `select` and `poll`, non-blocking I/O, `fcntl`, `ioctl`
- [ ] Resource limits, `times`, `uname`
- [ ] `init` with startup scripts, `getty`, `login`
- [ ] `/proc` for `ps`

**Exit:** log in as a normal user, run a pipeline, stop it with Ctrl-Z, resume it.

## Phase 8: mksh and userland

- [ ] Cross-build mksh with `Build.sh` against mlibc
- [ ] Our own core utilities, starting with `ls`, `cat`, `cp`, `mv`, `rm`,
      `mkdir`, `ln`, `chmod`, `ps`, `kill`
- [ ] `sed`, `awk`, `grep`, `find`, `tar`, `gzip`, `diff`, `patch`, `make`
      (port existing ones, or toybox, where writing our own would stall things)
- [ ] A small editor
- [ ] Replace the in-kernel prompt with `init` and mksh; keep a rescue prompt

**Exit:** the mksh test suite mostly passes; known failures are listed.

## Phase 9: disk

- [ ] PCI enumeration (UniNorth) guided by the device tree
- [ ] Mac I/O ATA driver with DBDMA; polled reads first
- [ ] Apple Partition Map
- [ ] Block cache and write-back
- [ ] ext2 reading, with byte swapping
- [ ] Our own ext2 write code: block and inode allocation, directories,
      truncate, delete (not ported from yanix)
- [ ] Filesystem creation and checking tools
- [ ] Clean shutdown and `sync`
- [ ] Boot from disk through Open Firmware, netboot still available
- [ ] Swap (later)

**Exit:** survives repeated write tests and power cuts on a disk image, and
passes `e2fsck` on the host; only then on the eMac.

## Phase 10: networking

- [ ] Ethernet driver for the eMac's Sun GEM
- [ ] ARP, IPv4, ICMP, UDP, TCP
- [ ] Socket API, Unix domain sockets
- [ ] DHCP, DNS, a file fetch tool

**Exit:** copy a file from the PC and check its hash.

## Phase 11: toolchain bootstrap

```
clang on the PC (cross)
  └─ PCC, plus binutils
       └─ TCC with our PowerPC backend
            └─ GCC 4.7 (the last GCC a plain C compiler can build)
                 └─ GCC 9.5
                      └─ current GCC (needs C++14)
```

GCC 4.7 is the goal of the early chain: from 4.8 onwards, building GCC needs a
C++ compiler. GCC's documentation suggests 9.5 as a stepping stone to newer
releases.

### Evidence so far

From the bootstrapping wiki's
[C compilers](https://bootstrapping.miraheze.org/wiki/C_compilers) page (last
edited 2019):

| Step | Result |
|---|---|
| PCC builds TCC (mob) | yes |
| PCC builds GCC 4.7 directly | no (compiler error in `libdecnumber`) |
| TCC builds GCC 4.7.4 | yes, C only |

The working GCC build used TCC mob commit
`53c5fc2246270e0242903de0152a9a5d40f3d679`, GMP 4.2.4, MPC 0.8.1 and MPFR 2.3.1
on Debian 9.6, and needed several GB of disk. The same steps failed on a newer
Debian, so pin versions. These results are not from PowerPC, and C++ still has
to be tried.

**PCC**
- [ ] Test its PowerPC backend: 64-bit integers, structs, varargs, function
      pointers, floating point. Its PowerPC README lists gaps in these; it may
      be out of date, so measure
- [ ] Pick the assembler and linker (binutils is the likely answer)
- [ ] Fix, then run PCC natively and check it rebuilds itself

**TCC** (small and self-contained, a good compiler to add a backend to)
- [ ] Code generator following the 32-bit System V PowerPC ABI
- [ ] Assembler, relocations and ELF linking for PowerPC
- [ ] Runtime support (`libtcc1`)
- [ ] Handle mlibc's headers
- [ ] TCC rebuilds itself and the output matches between generations

**GCC**
- [ ] `powerpc-yaunix` target for binutils and each GCC version
- [ ] GMP, MPFR, MPC
- [ ] GCC 4.7 with C and C++, then 9.5, then current

Try each step cross-compiled on the PC first: it finds compiler bugs much
faster than building on a 1 GHz machine. Watch RAM and time for the GCC builds.

**Exit:** each compiler builds the next one on the eMac.

## Phase 12: self-hosting

- [ ] Meson, Ninja, Python and other build tools
- [ ] Rebuild mlibc, the toolchain, userland and kernel on the eMac
- [ ] Boot the result, then rebuild once more from it

**Exit:** no file in a release needs the PC.

## Phase 13: package manager

- [ ] Package format: files, metadata, dependencies, hashes
- [ ] Install, remove, upgrade, with rollback
- [ ] Build recipes, run on the PC at first and natively later
- [ ] Repository over the network

Recipes are worth starting at Phase 8, so ports are recorded from the beginning.

## Later

Dynamic linking, sound, graphics, USB mice and storage, sleep, other G4 Macs,
two CPUs.
