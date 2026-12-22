# YAUNIX roadmap

YAUNIX aims to be a real UNIX for PowerPC Macs, developed on an eMac G4: a
multi-user, preemptive system with protected processes, a POSIX userland, and
the ability to rebuild all of itself on the machine.

Read **Milestones** first: they put the goals in the order we want to reach them,
so there is a real OS early. The phases further down are the detailed backlog,
and a milestone pulls in only the part of each phase it needs.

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
- Cooperative scheduling first (tasks switch when they block or yield, and the
  keyboard is polled in the idle loop). Preemption comes with the timer interrupt.
- System calls: number in r0, arguments in r3-r8, result in r3, error flagged
  in CR0[SO] with r3 = errno, unless the M1 spec finds a reason not to.
- Initial RAM disk: a `cpio` archive in `newc` format. Every PC has the tool,
  and the reader is about a hundred lines. `tar` is the alternative.
- The kernel prompt keeps only debugging and test commands (see
  **The kernel prompt**). Everything else is a program on the RAM disk.

## Rules

1. Each phase ends with a test that passes in QEMU **and** on the eMac.
2. Nothing writes to a real disk until the same code has passed on disk images.
3. Keep a known-good kernel bootable. Netboot stays working forever.
4. Phases and tracks can be worked in any order, as long as an item's needs
   are done. Prefer the milestone order unless there is a reason not to.

---

## Milestones: a real OS first

M1 to M4 are the shortest path to a shell. Hardening (M5) and the big
subsystems (disk, network, compilers) come after, and several of those can start
earlier on the PC. Each milestone ends with a test on QEMU **and** on the eMac.

**M0, done.** Netboots on the eMac. Boot stage and higher-half kernel, device
tree copy, page allocator, hashed page tables with demand faults, `vm_map`.

**M1: the first user program.** The kernel runs one process to completion, with
no timer, no scheduler and no `fork`.
The spec is [docs/USER.md](docs/USER.md).
- Needs, Phase 1: per-process segment registers and user VSIDs, and one software
  page table per address space (`vm.c` made per process).
- Needs, Phase 3: user mode and `sc` entry and return, safe copy to and from
  user memory, and a user fault kills the process instead of the kernel.
- Needs, Phase 4: the syscall table and ABI header, the ELF32 loader, the
  initial stack, and a tiny freestanding `init`. Syscalls: `write`, `read`
  (polled keyboard), `exit`, `brk`.
- Needs, Phase 5: the RAM disk mounted in the RAM filesystem.
- Does not need: interrupts, a scheduler, `fork`, disk.
- **Exit:** `init`, a static ELF from the RAM disk, prints a line and echoes keys.
  A bad pointer or an illegal instruction kills it and returns to the prompt.

**M2: boot chain.** The loader and the kernel become separate files, and the
loader brings the RAM disk (see **Boot chain**).
- **Exit:** netboot fetches `kernel.elf` and an initrd as two files and boots to
  `init`. Replacing the kernel does not mean rebuilding the loader.

**M3: many processes, and C programs.**
- Needs, Phase 3: task structure, context switch, cooperative scheduler,
  `fork` (a plain copy first, copy-on-write later), `execve`, `exit`, `waitpid`.
- Needs, Phase 4: `mmap`, `munmap`, `brk`, the thread pointer.
- Needs, Phase 5: vnode layer, file descriptor table, path lookup, tmpfs, devfs
  (`console`, `null`, `zero`), pipes.
- Needs, Phase 6: `sysdeps/yaunix`, `abis/yaunix`, the clang cross file, a static
  `libc.a`, the headers.
- **Exit:** a C program built with clang against mlibc runs on the eMac. It
  forks, pipes, execs and waits.

**M4: a shell.**
- Needs, Phase 7: a minimal TTY (line discipline, echo, canonical mode,
  `termios` basics).
- Needs, Phase 2: console scrolling, cursor and ANSI escapes.
- Needs, Phase 8: mksh and our own core utilities cross-built, `init` replacing
  the kernel prompt, a rescue prompt kept.
- **Exit:** boot to an mksh prompt from the RAM disk. `ls | cat`, redirection and
  scripts work. The kernel's `ls` and `cat` commands are gone.

**M5: preemptive and protected.**
- Needs, Phase 2 in full: decrementer, OpenPIC, interrupt-driven keyboard,
  deferred work, sleep and timeouts.
- Needs, Phase 3: preemptive scheduler and locks. Phase 7: signals, job control,
  users and permissions.
- Needs, Phase 1: guard pages, copy-on-write, RAM above 768 MB, no more BATs.
- **Exit:** the Phase 3 and Phase 7 exit tests.

After M5, **disk** (Phase 9), **network** (Phase 10), **self-hosting** (12) and
**packages** (13) can go in any order.

### Tracks

Different tracks can move at the same time, so a blocked one does not stall the
rest.

| Track | Phases | Waits for | When |
|---|---|---|---|
| Kernel core | 1, 2, 3, 4, 5, 7 | nothing | M1, M3, M5 |
| Boot chain | Boot chain | `bootinfo` (exists) | M2, any time |
| Libc and userland | 6, 8 | the syscall ABI from M1 | M3, M4 |
| Toolchain | 11 | nothing, until it has to run on YAUNIX | any time, on the PC |
| Storage | 9 | M4 | after M4 (a RAM disk comes earlier) |
| Network | 10 | M4 | after M4 (a UDP log can come earlier) |
| Dev tools | serial console, test setup | nothing | any time |

### The kernel prompt

`ls` and `cat` live in the kernel now because there was nothing else. They stay
until M4, when mksh and our own coreutils replace them, and are then removed.

What the prompt keeps are the debugging and test commands: `ver`, `help`,
`test`, `dmesg`, `mem`, `vm`, `dt`, `panic`, `crash`. Proposed: they stay
reachable as a **rescue prompt** (a boot argument or a key at boot), and the
useful ones also become syscalls (`klog` to read the log, `ktest(name)` to run a
self-test), so `dmesg` and a test runner can be ordinary programs. Once users
exist (Phase 7), the debug syscalls are root only.

## Boot chain

Today one ELF holds the boot stage and the kernel. Split it:

- **Loader** (`build/loader.elf`): runs under Open Firmware at physical addresses
  and is the only code that calls the firmware. It reads files from the device it
  booted from, loads the kernel and the RAM disk, copies the device tree, fills in
  `struct bootinfo`, and enters the kernel with `mmu_enter`. This is today's boot
  stage (`boot/`, `of.c`, `of_tree.c`) as its own program.
- **Kernel** (`build/kernel.elf`): never calls the firmware. It is already linked at
  `KERNEL_BASE` plus its physical address; the loader reads its program headers
  to place it.
- **Initrd**: the RAM disk archive, loaded into RAM by the loader, passed in
  `bootinfo` as address and size, and mounted as the root.
- **Handoff**: `bootinfo` gets a magic, a version and a size, plus the initrd and a
  boot command line (`root=`, `rescue`, ...). The kernel refuses another major
  version and says why.

Items:
- [ ] Loader as its own binary, build target and linker script
- [ ] Read a file from the boot device with `open` and `read` (TFTP when
      netbooting, a partition once Phase 9 exists)
- [ ] Load `kernel.elf`, checking every ELF field, and the initrd
- [ ] `bootinfo` v2: version, size, initrd, command line
- [ ] QEMU: the initrd through `-initrd` (OpenBIOS puts it in `/chosen`); the
      kernel through `-netdev user,tftp=...` and `boot net`, to be tried. The
      combined image stays as a build target for `-kernel` until then
- [ ] Rescue and choice: boot the previous kernel, or stop at a rescue prompt
- [ ] Boot from disk (Phase 9): the loader reads the kernel from the root partition

**Exit:** netboot loads two separate files and boots to `init`. A known-good
kernel is still kept, as in Rule 3.

---

## Phase 0: foundations (mostly done)

Done: Open Firmware boot, boot stage and kernel proper, framebuffer text, crash dump, heap,
read-only RAM filesystem, polled OHCI USB keyboard.

- [x] `printk` with real formatting, log levels and a ring buffer
- [ ] Serial console for QEMU's `mac99` (the ESCC), mirrored from `printk` and
      readable, so headless runs and CI work; the eMac itself has no easy serial port
- [ ] Network debug output: a UDP log, once Phase 10 has a driver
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
- [x] Segment registers and address-space IDs (`struct aspace`, contexts and
      VSIDs `ctx * 16 + segment`; user spaces are not entered yet)
- [ ] Growable kernel heap on top of the page allocator
- [ ] Uncached and guarded mappings for device registers (`vm_map` can do it;
      the framebuffer and USB still use BATs)
- [ ] Guard pages under kernel stacks

**Exit:** a test maps, faults on, protects and unmaps pages without leaks.

## Phase 2: interrupts and time

Needed for preemption (M5), not for M1 to M4: until then the kernel is
cooperative and polls. Console scrolling and ANSI escapes are needed by M4.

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

Order of work: one process first (M1), then context switch and a cooperative
scheduler (M3), then preemption once Phase 2's timer exists (M5).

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

Starts in M1 with one process and four syscalls; the rest arrives with M3.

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

The RAM disk, tmpfs and devfs are pulled forward (M1 and M3). A real disk is
not needed for any of the first four milestones.

- [ ] Vnode layer with reference counts, per-filesystem operations, mounts
- [ ] Open file table shared across `fork` and `dup`
- [ ] Path lookup: `.`, `..`, symlinks, working directory, permissions
- [ ] tmpfs (writable), devfs (`null`, `zero`, `random`, `tty`, `console`)
- [ ] Hard links, rename, unlink while open, timestamps
- [ ] Pipes and FIFOs with blocking and `poll`
- [ ] Initial RAM disk (`cpio`), loaded by the loader and mounted as the root
      before anything else (M1)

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
- [ ] Replace the in-kernel prompt with `init` and mksh; keep a rescue prompt.
      The kernel's `ls` and `cat` commands are removed (M4)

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
