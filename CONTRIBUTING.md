# Contributing

## Toolchain

No cross GCC is needed. You need `clang`, `ld.lld`, `llvm-nm`, `make`, and
`qemu-system-ppc`; for tests, Python 3 with `pexpect`; for netbooting, `dnsmasq`. Known to work: clang/lld 23.1.5,
QEMU 11.1.4, on Arch Linux.

## Build, run and test

From the repository root:

```sh
make            # builds into build/
make run        # opens a QEMU window; type in it. Close the window to quit
make test       # boots in QEMU at 256 MB and 768 MB, runs the self-tests
make clean
```

Boot `build/yaunix.elf` on real hardware. `build/yaunix-qemu.elf` is the same
kernel with a load address of 0, because QEMU's `-kernel` relocates by physical
address.

To use the prompt by hand, run QEMU with a display. The console is the screen
and the keyboard is the USB one, so the machine needs a USB keyboard: plain
`-M mac99` has none, `via=pmu` adds a keyboard and a mouse (or add
`-device usb-kbd`). There is no serial console, so `-nographic` shows nothing.

```sh
qemu-system-ppc -M mac99,via=pmu -cpu g4 -m 256 -kernel build/yaunix-qemu.elf
```

Other front ends for QEMU (UTM, virt-manager, ...) need the same: machine
`mac99`, a G4 CPU, a window, a USB keyboard, and `build/yaunix-qemu.elf` as the
kernel (it must be the `-qemu` one, linked to load at address 0).

GitHub Actions builds and tests every push and keeps `yaunix.elf` as a download.
Pushing a tag such as `v0.1` also publishes it as a release.

## User programs and the RAM disk

`user/` holds the test programs (`user/<name>/<name>.c`, with `crt0.S`, `sys.h`
for the system calls and `user.ld`). They are built with the same clang,
soft-float and with no libc, and linked at `0x10000000`. `make` packs them,
with the files in `initrd-root/`, into `build/initrd.cpio` using
`tools/mkinitrd.py`, and that archive is linked into the kernel image. To add a
program, add its name to `UPROGS` in the Makefile. To add a plain file, put it
in `initrd-root/`. Both show up in `ls` and can be started with `run`.

## Netboot on an eMac

Nothing is written to the Mac's disk.

1. Connect the Mac to your PC by Ethernet. The PC needs an address on that link
   and something handing out addresses (for example a NetworkManager "shared"
   connection, which gives the PC `10.42.0.1`).
2. Power the Mac on into Open Firmware (see step 4) so the link comes up, and
   check that the PC has its address with `ip -4 addr`.
3. From the **repository root**, serve the build directory over TFTP (leave it
   running; allow UDP 69 in any firewall):

   ```sh
   cd /path/to/yaunix
   sudo dnsmasq -d -C /dev/null --port=0 --enable-tftp --tftp-root="$PWD/build" --listen-address=10.42.0.1 --bind-interfaces
   ```

4. On the Mac, hold **Cmd+Option+O+F** at power-on (**Win+Alt+O+F** on a PC
   keyboard), then:

   ```
   boot enet:10.42.0.1,yaunix.elf
   ```

`Cannot assign requested address` means the PC does not have `10.42.0.1` yet:
check the cable and that the Mac is on, or bring the connection up with
`nmcli connection up <name>`.

## Commands

At the YAUNIX prompt:

| Command | What it does |
|---|---|
| `help` | List commands |
| `ver` | Version |
| `ls [path]` | List a directory (paths are relative to `/`) |
| `cat path` | Print a file |
| `mem` | Test the kernel heap |
| `dmesg` | Show the kernel message log |
| `test` | Run the kernel self-tests |
| `fuzz [seed [scale]]` | Randomised checks of address spaces, uaccess, system calls and user mode (see docs/FUZZ.md) |
| `run path [args]` | Run a program from the RAM disk (`run /init`, `run /bin/fault`, ...) and print its exit status |
| `panic` | Deliberate panic with a backtrace |
| `vm` | Show the hashed page table's address and use |
| `dt` | Show where the device tree copy is |
| `crash` | Deliberate trap, shows our crash dump |
| `exit` | Nothing to return to: the firmware is gone |

At the Open Firmware prompt: `mac-boot` continues into Mac OS, `shut-down`
powers off.

## Writing code

- The CPU is 32-bit **big-endian**. Be careful with on-disk and on-wire formats.
- Kernel code is built without floating point or AltiVec.
- Open Firmware calls (`of_*`) are only valid in the boot stage (`kernel/arch/ppc/boot/`,
  `of.c`, `of_tree.c`). The kernel proper never calls the firmware. See
  [docs/VM.md](docs/VM.md).
- To port a yanix file, move it from `reference/yanix/` into `kernel/`, add it to
  `KSRCS` in the top-level `Makefile`, and review it as new code.
- The kernel has no libc and no host headers. Declarations live in
  `kernel/include/`.
- Formatting follows `.clang-format`.

## Before sending a change

- `make` with no warnings, and `make test`.
- Say what you tested it on. QEMU passing does not mean real hardware works.
- Update [PROGRESS.md](PROGRESS.md), [TODO.md](TODO.md) and, if the plan changed,
  [ROADMAP.md](ROADMAP.md).
- List the files you changed.
