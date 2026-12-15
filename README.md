# YAUNIX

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
cd kernel/arch/ppc
make
make run        # QEMU; Ctrl-A then X quits
```

## Source layout

| Path | Contents |
|---|---|
| `kernel/arch/ppc/` | The PowerPC port. This is what builds. |
| `kernel/mm/`, `kernel/fs/`, `kernel/proc/`, ... | yanix code, mostly not built |
| `kernel/arch/i386/`, `bootloader/`, top-level `Makefile` | Upstream x86 code, to be removed |

## Credits and licence

yanix is copyright (c) 2020 Robbe De Greef, under the MIT licence. YAUNIX keeps
that licence; see [LICENSE](LICENSE).
