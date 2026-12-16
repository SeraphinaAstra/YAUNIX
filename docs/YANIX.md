# What YAUNIX takes from yanix

Checked 2026-12-15 against upstream commit `f20a34e`.

## How much is in the kernel today

Code and read-only data in the linked kernel (`.text` + `.rodata`, without the
symbol table), measured 2026-12-16:

| Source | Share |
|---|---|
| New YAUNIX code | about 80% |
| yanix (`font.c`, `linkedlist.c`, `vfs.c`, `string.c`) | about 20% |
| yanix without the font | about 13% |

## Where it lives

| Built (under `kernel/`) | Upstream path |
|---|---|
| `drivers/font.c` | `kernel/drivers/video/font.c` |
| `mm/linkedlist.c` | `kernel/mm/linkedlist.c` |
| `fs/vfs.c` | `kernel/fs/vfs/vfs.c` |
| `lib/string.c` | `kernel/libk/string/string.c` |

Some yanix headers are also in `kernel/include/`. Everything else is under
`reference/yanix/` with its upstream path. It is not built.

## C library

yanix is built on newlib. YAUNIX is moving to mlibc. The i386 newlib `sysroot/`
has been removed (it is still in the git history), and the kernel uses no libc.
There is no PowerPC userland yet.

## Verdicts

Paths below are upstream paths.

yanix is an x86 hobby kernel. Reusing its ideas is often easy; reusing its code
needs review every time. These verdicts come from reading the main files, not
every line.

**Keep or port**

| File | Note |
|---|---|
| `drivers/video/font.c` | In use |
| `libk/string/string.c` | In use |
| `mm/linkedlist.c` | In use as the heap; later sits on the page allocator |
| `yanix/ds/ringbuffer.c`, `ds/queue.c` | Likely portable; review when needed |
| `yanix/tty/tty_dev.c` | Reuse the escape sequence parsing |
| ext2 structures and read logic | Port with byte swapping and new error checks |

**Use as a design reference, then rewrite**

| Area | Why |
|---|---|
| `fs/vfs/vfs.c` | No reference counts or real mounts; needs a vnode layer (in use until then) |
| `fs/filedescriptor.c`, `fs/vfs/pipe.c` | Descriptors need a shared open file table; `pipe_close` returns before freeing; full pipes do not block |
| `yanix/execute/elf.c`, `exec.c` | Accepts x86 only, ignores several errors, x86 user-mode jump |
| `proc/tasking.c`, `sched.c` | x86 switching; `free_task` is an endless loop; signals are partial |
| `proc/syscalls/` | Many stubs; x86 register convention. The list is a useful checklist |
| `net/` | Very early; the socket layer shape may help |

**Do not use**

| Area | Why |
|---|---|
| ext2 write path | We write our own. yanix's block and inode allocators write without the partition offset, and `ext2_add_dir` is a stub, so it would corrupt a disk |
| `mm/paging.c`, `fault.c`, `arch/i386/`, `bootloader/` | x86 only |
| `drivers/ata`, `ps2`, `cmos`, `video/vga`, `vesa`, `networking/` | Hardware the eMac does not have, or accesses differently |
| `system/yash`, `shtools` | Replaced by mksh and our own utilities |
| `apps/winserv`, `libs/` | Out of scope for now |

## Licence

yanix is MIT, copyright 2020 Robbe De Greef. Keep the notice in
[LICENSE](../LICENSE).
