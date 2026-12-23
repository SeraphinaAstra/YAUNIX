# YAUNIX

[![Ask DeepWiki](https://deepwiki.com/badge.svg)](https://deepwiki.com/SeraphinaAstra/YAUNIX)

A UNIX for PowerPC Macs, developed on an eMac G4. YAUNIX began as a fork of
[yanix](https://github.com/RobbeDGreef/yanix) by Robbe De Greef and is now
heading its own way.

## Goals

- **A real UNIX:** protected processes, preemption, signals, job control,
  users and permissions, a POSIX userland.
- **mlibc** as the C library and **mksh** as the shell.
- **Self-hosting:** PCC, then TCC, then GCC 4.7, then modern GCC, until the
  whole system rebuilds itself on the machine.
- **PowerPC only**, targeting the eMac G4 (PowerMac4,4).
- **Easy to recover:** a broken change should never leave you stuck.

## Where it is

It netboots, gives a small in-kernel prompt with `ls` and `cat` over built-in
files, and can take the MMU, screen and keyboard over from Open Firmware. It is
**not** a usable OS yet: no processes, user programs, disk or writable files.

- [ROADMAP.md](ROADMAP.md): the full plan
- [TODO.md](TODO.md): what comes next
- [PROGRESS.md](PROGRESS.md): what works, and where it was tested
- [docs/YANIX.md](docs/YANIX.md): what we reuse from yanix
- [CONTRIBUTING.md](CONTRIBUTING.md): toolchain, building, running on an eMac

## Quick start

```sh
make          # builds build/yaunix.elf (hardware) and build/yaunix-qemu.elf
make run      # QEMU; Ctrl-A then X quits
make test     # boot tests in QEMU
```

## Source layout

| Path | Contents |
|---|---|
| `kernel/arch/ppc/` | Boot code, exceptions, Open Firmware, linker script |
| `kernel/core/` | Entry and prompt, `printk`, `panic` |
| `kernel/mm/` | Page allocator and kernel heap |
| `kernel/fs/` | VFS and RAM filesystem |
| `kernel/drivers/` | Framebuffer, font, USB keyboard |
| `kernel/lib/`, `kernel/include/` | Kernel helpers and headers |
| `tests/` | QEMU boot tests, also run by GitHub Actions |
| `reference/yanix/` | yanix code that is not built, kept to port from |
| `docs/` | Design notes |

## Credits and licence

yanix is copyright (c) 2020 Robbe De Greef, under the MIT licence. YAUNIX keeps
that licence; see [LICENSE](LICENSE).
