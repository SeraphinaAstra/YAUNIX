# M1: the first user program

Spec for milestone M1 in [ROADMAP.md](../ROADMAP.md). It is written before the
code, so it can be argued with. Everything marked **proposed** can change until
the code depends on it. The memory machinery it builds on is in
[VM.md](VM.md).

## Goal and limits

The kernel loads a static ELF from a RAM disk, runs it in user mode until it
exits or faults, and returns to the kernel prompt.

In scope: one process at a time, run to completion; four syscalls; a RAM disk;
user faults kill the process, not the kernel.

Out of scope, on purpose: interrupts (EE stays off), a scheduler, `fork`,
`exec`, signals, files other than the console, floating point in user code,
dynamic linking, `mmap`. Each has a later milestone.

**Exit test (QEMU and the eMac):** `run /init` prints a line, echoes the keys
typed, and exits with status 0. `run /bin/fault` dereferences NULL, is killed
with a message, and the prompt still works afterwards.

## Pieces

| Piece | Where (proposed) |
|---|---|
| Address spaces (generalised `vm.c`) | `kernel/arch/ppc/vm.c`, `vm.h` |
| User entry, kernel context save, `sc` and fault routing | `kernel/arch/ppc/usermode.S`, `trap.c` |
| Process: create, run, finish | `kernel/core/proc.c` |
| Syscall dispatch and handlers | `kernel/core/syscall.c` |
| Copy to and from user memory | `kernel/core/uaccess.c` |
| ELF loader | `kernel/core/elf.c` |
| RAM disk reader (`cpio`) mounted in the RAM filesystem | `kernel/fs/initrd.c`, `ramfs.c` |
| ABI header, shared with mlibc later | `abi/yaunix/syscall.h`, `errno.h` |
| User programs | `user/` (`crt0.S`, `user.ld`, `init/`, `fault/`, `badptr/`) |
| RAM disk builder | `tools/mkinitrd.py` |

## 1. A user process's address space

32-bit addresses; segments are 256 MB each.

| Virtual | Use |
|---|---|
| `0x00000000-0x0000ffff` | never mapped, so NULL dereferences fault |
| `0x00010000-0xafffffff` | the program: any `PT_LOAD` segment from the ELF |
| after the program | the heap, grown by `brk`, up to 16 MB in M1 |
| `0xbfff0000-0xbfffffff` | the stack: 64 KB mapped up front, top at `0xc0000000`, grows down. The page below it (`0xbffef000`) is never mapped, as a guard |
| `0xc0000000-0xffffffff` | kernel. Not reachable from user mode |

Segments 0x0-0xb are user, 0xc-0xf kernel (as today). The kernel keeps its VSIDs
(12 to 15, context 0).

**Contexts and VSIDs.** Each address space gets a context number `ctx` (1, 2, ...;
0 is the kernel). VSID of user segment `s` is `ctx * 16 + s`. 24 bits give a
million contexts. Never reuse a context until its hashed-table entries are
removed (see destroy below). Loading a process means writing SR0 to SR11 with
`0x20000000 | vsid` (Ks = 0, Kp = 1); SR12 to SR15 never change.

**Rights.** Supervisor key Ks = 0, user key Kp = 1 in every segment register.

| Page | PP | Kernel | User |
|---|---|---|---|
| user, writable | `10` | rw | rw |
| user, read-only | `11` | read | read |
| kernel-only, writable | `00` | rw | none |

There is no page-level execute right on this CPU, so user data is executable
(the segment N bit is per 256 MB). A kernel read-only page cannot be made
unreadable to user mode (`11` is user-read-only); the kernel has none yet. Note
that `vm.c` uses `10` and `11` for kernel pages today and **must change to
`00` and `11`**, or user mode could write kernel pages in segment 0xf. The kernel
BATs have only the supervisor valid bit (`Vs`) set, so user mode cannot reach
RAM or devices through them. Keep it that way.

**API (generalising `vm.c`).** `struct aspace` holds the page directory and the
context. The kernel's own space is one instance.

- `aspace_create()`, `aspace_destroy(as)`
- `aspace_map/unmap/protect/resolve(as, va, ...)`, with a new `VM_USER` flag
- `aspace_activate(as)`: load SR0-SR11 and `isync`
- `vm_fault()` picks the space by address (below `0xc0000000`: the current
  process; otherwise the kernel's) and only repairs a fault it has a mapping for

**Destroy.** Unmap every page and give it back to the page allocator, free the
tables, scrub the hashed table for every VSID of the context (scan all
entries; it is 256 KB), and flush the TLB (a `tlbie` loop over 64 pages, as in
`vm_init`). The page-allocator count must return to what it was.

## 2. Entering and leaving user mode

`proc_run(path, argv)` is called from the kernel prompt (`run /init`). (Step 2
has the lower layer it will sit on: `proc_create`, `proc_map_bytes`,
`proc_enter(p, entry, sp)` and `proc_finish`, in `kernel/core/proc.c`. The kernel
context saved is r1, r2, LR, CR and r13-r31.) It builds
the process, saves the kernel's context in the process structure (enough for a
`setjmp`-style return: r1, LR, CR, r14-r31), and enters user mode. M1 has one
process and no switching; `proc_finish()` returns to the saved context. M3
replaces this with real context switching.

**Entering:** build a `struct trapframe` for the user program, set `SRR0` to the
ELF entry, `SRR1` to the user MSR and every other register to 0 except r1
(stack pointer, below), then take the same restore path as an exception return
(`exc_restore`). User MSR = `0x5032`: ME, PR, IR, DR, RI. EE off, FP off.

**While in user mode** every entry to the kernel goes through `exc_common` and
`exc_dispatch` as today, on the exception stack. `sc` is vector `0xc00`.
Whether the interrupted code was user is `SRR1 & 0x4000` (PR).

**Leaving:** `exit` and a fatal fault both call `proc_finish(status)`, which
destroys the address space and jumps back to the saved kernel context. It resets
the nesting counter in `exc_dispatch`, which is otherwise only reset on return.
The kernel MSR is restored by the jump (it was `0x1030` when the context was
saved; the exception entry runs with `0x1032`, so set it explicitly).

**Initial stack.** r1 is 16-byte aligned and points at `argc`, then the `argv`
pointers, a NULL, the `envp` pointers (none), a NULL, then the auxiliary vector
(`AT_PAGESZ` = 4096 and `AT_NULL`), with the strings above that. r3 = argc, r4
= argv, r5 = envp as a convenience. This is the usual System V PowerPC form; it
is checked against mlibc's PowerPC `crt1` in M3 and changed here if it differs.
The M1 `init` does not care.

## 3. System calls

**Convention (proposed):** `sc` with the number in r0 and arguments in r3 to r8.
The result comes back in r3. On error, CR0[SO] is set and r3 holds a positive
`errno`; on success SO is clear. Programs must assume r0, r4-r12, CTR, XER and
CR0-CR1 and CR5-CR7 are clobbered; in M1 the kernel restores everything except
r3 and CR0, but nothing may rely on that.

**Numbers are our own**, not Linux's, in `abi/yaunix/syscall.h`, which has no
kernel includes so mlibc's `abis/yaunix` can use it unchanged in M3. Number 0 is
never valid.

| # | Call | M1 behaviour |
|---|---|---|
| 1 | `exit(status)` | `proc_finish(status & 0xff)` |
| 2 | `read(fd, buf, len)` | only `fd` 0, the console keyboard. Blocks (polls) until at least one key, returns what is there up to `len`. Raw: no echo, no line editing |
| 3 | `write(fd, buf, len)` | `fd` 1 and 2: the screen and the kernel log. Returns `len` |
| 4 | `brk(addr)` | `brk(0)` returns the current break. A new break maps or unmaps whole pages; fails with `ENOMEM` past the limit or when memory runs out |

Any other number, `ENOSYS`. Any other `fd`, `EBADF`. A bad user pointer,
`EFAULT`. A length that overflows or leaves the user area, `EFAULT`.

`errno` values use Linux numbering (`EPERM` 1 ... `EFAULT` 14, `EINVAL` 22,
`ENOSYS` 38), because mlibc already has a header for it.

User output is written through the kernel log as well as the screen, so the
QEMU boot test can read it from guest memory (the test reads the log, not the
framebuffer).

## 4. Copying to and from user memory

M1 has no other CPU and no interrupts, so a page cannot vanish between a check
and a copy. That makes a simple rule safe: **check, then copy**.

- `copy_from_user(dst, src, len)`, `copy_to_user(dst, src, len)`,
  `strncpy_from_user(dst, src, max)`, each returning 0 or `-EFAULT`.
- Check that `[addr, addr+len)` lies inside the user area and does not wrap.
- Walk it page by page in the current address space; every page must be mapped
  with the needed right (write for `copy_to_user`).
- Then copy with plain loads and stores. No fault can happen, so no fixup table
  is needed yet. ~~If the page is mapped in the software table but not yet in the
  hashed table, the copy takes a normal DSI and is repaired as usual.~~
  **As built (step 4):** the copy goes through the kernel's own mapping of the
  physical page (`phys_to_virt` of what `aspace_access` returned), not through
  the user address. The temporary framebuffer and USB BATs cover parts of
  segments 8 and 9, which are user addresses, and a user address there would hit
  the BAT instead of the user's page. There is no DSI and no hashed-table
  involvement; the same code is right once the BATs are gone.
- `strncpy_from_user` returns 0, `-EFAULT`, or `-ERANGE` when there is no NUL in
  the first `max` bytes. A failed call copies nothing (`strncpy_from_user` may
  leave part of the string in `dst`).

When M5 brings interrupts and several tasks, this becomes a fault-fixup table.
Keep all user access inside these functions so there is one place to change.

## 5. User faults

An exception with `SRR1 & 0x4000` set that is not `sc` kills the process:

| Vector | Cause |
|---|---|
| `0x300`, `0x400` | no mapping, or a write to read-only memory |
| `0x600` | alignment |
| `0x700` | illegal instruction, privileged instruction, trap |
| `0x800` | FP unavailable (user programs are soft-float in M1) |

The kernel prints `process N killed: <what> at pc=<pc> addr=<dar>`, calls
`proc_finish(0x80 | vector>>8)`, and the prompt returns. `run` reports the exit
status. Kernel-mode exceptions still print the crash dump and halt, exactly as
now.

A DSI in user mode first goes to `vm_fault()`; only if that cannot repair it is
the process killed. In M1 nothing is mapped on demand for user spaces, so every
user DSI that is not a hashed-table miss is fatal.

## 6. ELF loading

Accepted: `ET_EXEC`, `EM_PPC`, `ELFCLASS32`, `ELFDATA2MSB`, `e_phentsize` and
`e_phnum` sane, and the file fully inside its buffer. Only `PT_LOAD` is used
(`PT_NOTE`, `PT_GNU_STACK` and the like are ignored; `PT_INTERP` and `PT_DYNAMIC`
are refused).

Every `PT_LOAD` must have `p_filesz <= p_memsz`, lie inside
`[0x10000, 0xb0000000)`, not wrap, and not overlap another segment or the stack.
Segments may share a page. A page is writable if any segment on it is writable.

For each page: allocate, zero, copy the file bytes that belong there, map it
with `VM_USER`. For pages that hold code, flush the data cache and invalidate the
instruction cache (`dcbst`, `sync`, `icbi`, `isync` per cache line) before
running. The heap starts at the page above the highest segment. Anything that
fails after the first allocation destroys the space again, so a failed load
leaks nothing (and the self-test checks that).

## 7. The RAM disk

Format (proposed): **`cpio` in `newc`**. Each entry is a 110-byte ASCII header
(`"070701"` and thirteen 8-digit hex fields: ino, mode, uid, gid, nlink, mtime,
filesize, devmajor, devminor, rdevmajor, rdevminor, namesize, check), then the
name with its NUL, padded to 4 bytes, then the data, padded to 4 bytes. The end
is an entry named `TRAILER!!!`.

The reader validates everything (magic, hex digits, sizes inside the buffer, a
name with no `..` component) and adds each regular file and directory to the RAM
filesystem. File data is not copied: the node points into the archive, which
stays in memory.

`tools/mkinitrd.py` builds the archive from a directory in Python, so no `cpio`
tool is needed in CI. `build/initrd.cpio` is a Makefile target from `user/` and
`initrd-root/`.

**Where it comes from.** Until the boot chain is split (M2) the archive is
linked into the kernel image (`fs/initrd_blob.S`, `.incbin` of
`build/initrd.cpio`), so it needs no reserved pages and no `bootinfo` field.
At M2 the loader reads it from the network or disk, passes `initrd_phys` and
`initrd_size` in `bootinfo`, and the kernel reserves those pages; only the
caller of `initrd_load` in `main.c` changes. *(Implemented in M1 step 5.)*

The built-in files in `ramfs.c` (`README`, `etc/motd`) moved into the RAM disk (`initrd-root/`),
and `ls` and `cat` keep working on the merged tree until M4.

## 8. User programs and their build

`user/` is built with the same clang, as freestanding static executables:
`clang --target=powerpc-unknown-elf -ffreestanding -nostdlib -mcpu=7400
-msoft-float -mno-altivec -O2`, linked by `ld.lld -m elf32ppc -static` with
`user/user.ld` (base `0x10000000`). No libc, no startup beyond `crt0.S`, and
syscalls are `sc` wrappers in one small header.

| Program | Does |
|---|---|
| `/init` | prints a line, reads keys until Enter, echoes them back, prints the line it read, exits 0 |
| `/bin/fault` | stores to address 0 |
| `/bin/badptr` | `write(1, (void*)0xdead0000, 16)` and `write(1, kernel_address, 16)` must return `EFAULT`; then prints "badptr ok" and exits |
| `/bin/illegal` | executes an illegal instruction |
| `/bin/brk` | grows the heap by a few pages, writes to all of it, shrinks it, exits |

## 9. The kernel side: `run`

`run <path> [args]` is a new prompt command: look up the file in the RAM
filesystem, load it, run it, and print `exited with status N` (or the kill
message). `ls` and `cat` stay until M4. Nothing starts automatically in M1.

## 10. Order of work

Each step is its own commit, passes `make test`, and does not need the later
ones.

1. **Address spaces.** Generalise `vm.c` into `struct aspace`; add contexts,
   VSIDs and `VM_USER`; change the kernel page rights to `00` and `11`.
   *Test:* the existing vm self-test passes unchanged; a new test makes two
   spaces map the same address to different pages and reads each back after
   `aspace_activate`; destroy returns every page and leaves no hashed entries.
2. **Enter and leave user mode** with a program of a few hand-written
   instructions in kernel memory (`li r0,1; li r3,42; sc`). Adds the `sc` vector,
   the dispatch table with `exit`, the kernel context save and `proc_finish`.
   *Test:* `exit(42)` returns to the prompt with status 42; run it twice.
3. **User faults.** Route `PR` exceptions to the kill path.
   *Test:* hand-written programs that store to 0, run an illegal instruction and
   jump to a kernel address are each killed, and a kernel command still works
   after each.
4. **Copy to and from user memory, and `write` and `read`.** *Test:* a
   hand-written program prints through `write`; `badptr`-style bad pointers give
   `EFAULT`.
5. **ELF loader, RAM disk, `tools/mkinitrd.py`, the `user/` build, `run`.**
   *Test:* the boot test runs `/init` (keys typed through the monitor), then
   `/bin/fault`, `/bin/badptr`, `/bin/illegal`.
6. **`brk`.** *Test:* `/bin/brk`; the page count is unchanged afterwards.
7. **Docs.** Update ROADMAP, PROGRESS, TODO, CONTRIBUTING (`run`), and VM.md.

After step 5 it can be tried on the eMac. Real-hardware details to watch: the
instruction-cache flush, `tlbie` and `tlbsync`, and that user mode really cannot
touch kernel memory.

## Decisions (confirmed 2026-12-22)

- Syscall numbers of our own, not Linux's. `errno` values keep Linux numbering,
  because mlibc already has a header for it.
- `cpio` in `newc` format for the RAM disk, built by `tools/mkinitrd.py`.
- `run <path>` is the manual way to start a program in M1.
- User code is soft-float until M3: hardware floating point means saving the FP
  registers, which waits for the scheduler.
