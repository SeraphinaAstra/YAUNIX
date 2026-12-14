# YAUNIX

A small Unix-like, POSIX-ish operating system for PowerPC Macs, developed on an
eMac G4. YAUNIX is a fork of [yanix](https://github.com/RobbeDGreef/yanix) by
Robbe De Greef ("Yet Another uNIX clone"), taken in its own direction.

## Goals

- **PowerPC only.** The target is the eMac G4 (PowerMac4,4) with Apple Open Firmware.
- **Good for bootstrapping.** Enough system and tools to build more software from.
- **Modifiable from the inside.** Eventually YAUNIX rebuilds itself on the machine,
  using a fork of [PCC](https://github.com/PortableCC/pcc).
- **Easy to recover.** A broken change should never leave you stuck.
- **Small**, and mostly a terminal.

## Where it is

It netboots, gives you a tiny prompt with `ls` and `cat` over built-in files, and can take the MMU and screen over from
Open Firmware. It is **not** a usable OS yet: no disk filesystem, processes, user
programs, or keyboard driver of its own.

- [PROGRESS.md](PROGRESS.md): what works, and where it has been tested
- [TODO.md](TODO.md): what comes next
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
| `kernel/arch/ppc/` | The PowerPC port. This is what currently builds. |
| `kernel/mm/`, `kernel/fs/`, `kernel/proc/`, ... | yanix code, being ported piece by piece |
| `kernel/arch/i386/`, `bootloader/`, top-level `Makefile` | Upstream x86 code, to be removed as it is replaced |

## Credits and licence

yanix is copyright (c) 2020 Robbe De Greef, under the MIT licence. YAUNIX keeps
that licence; see [LICENSE](LICENSE).
