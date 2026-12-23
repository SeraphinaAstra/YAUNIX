# Fuzzing and verification

`fuzz [seed [scale]]` at the prompt runs `kernel/core/fuzz.c`. The seed makes a
run repeatable; scale multiplies the number of rounds (scale 1 is 2000 address
space operations, 400 system calls and 60 random programs, a few seconds under
QEMU). `make test` runs `fuzz` with seed 1. The output is short on purpose (the
log buffer is 16 KB): at most ten failed checks, then `fuzz: ok (seed N)` or
`fuzz: FAILED (...)`.

## What it checks

1. **Address spaces against a model.** Two user spaces share one 64-page window
   at `0x103f0000` that crosses a 4 MB boundary (two second-level tables). A
   shadow table records the frame and rights of every page. Random multi-page
   `aspace_map`, `aspace_unmap`, `aspace_protect`, `aspace_resolve`,
   `aspace_access` and `vm_fault` are compared with it, including the rule that
   unmap and protect return -1 when any page of the range is absent but still
   treat the present ones. The kernel also reads and writes through the user
   addresses after `aspace_activate`, which only works if the two spaces'
   VSIDs really keep them apart. Every 16 rounds the hashed page table is swept:
   an unmapped page has no entry, and an entry that exists has the right frame
   and rights (PP 10 writable, 11 read-only).
2. **uaccess.** Random ranges, half of them starting or ending at a page
   boundary, against the model: `user_range_ok`, `copy_to_user` and
   `copy_from_user` must agree with it, copy the right bytes, and a failed
   `copy_to_user` must change nothing. A fixed list of wild addresses (zero,
   wrapping ranges, the edge of user space, kernel addresses, the framebuffer
   and USB windows) must always be refused.
3. **System call entry.** Random trap frames: the result and errno, CR0[SO], and
   every other register must be as expected. `exit` and `brk` are left out
   (`brk` joins the model in M1 step 6); `read` and `write` only with arguments
   that cannot block or print.
4. **Random programs.** 1024 random instruction words, with no branch, `sc` or
   `rfi`, run in user mode with registers full of interesting pointers (user
   pages, kernel RAM, kernel virtual memory, the USB and framebuffer windows).
   Whatever happens, the process must end by exit or by being killed, and
   afterwards SDR1, SR12 to SR15, the eight instruction and eight data BATs,
   SPRG0, MSR, a checksum of the exception vectors and a checksum of the kernel
   text must be what they were, no exception is still being handled, the kernel
   space is active, no pages are lost and the process left nothing in the hashed
   table.
5. **No leaks.** Free pages and hashed-table entries are the same at the end as
   at the start.

## How well it works

Checked by breaking the code on purpose and looking for the failure:

- `aspace_protect` that forgets to drop the old hashed entry: caught by the
  address space and vm self-tests.
- `user_range_ok` that misses a range whose last byte is the first byte of a
  page: the first version of the fuzzer did not find it (random ranges almost
  never end there); the page-boundary bias was added and it finds it at once,
  both as a wrong answer and as a partial write.

## Findings so far

None in the kernel code that steps 1 to 4 added: three seeds at scale 12 and the
default run pass. Static analysis (`clang --analyze`) found one real bug in
older code, a double free of `newpath` in `vfs.c` when `creat` fails (fixed), and
two false positives (`htab` as a null pointer, the deliberate bad free in
`memtest`).

## Not covered

- Everything is QEMU. Nothing here has run on the eMac.
- Random programs have no branches, so they cannot loop or reach the system call
  path; the system call entry is fuzzed on its own (item 3).
- Floating point and AltiVec are off, so those instructions only show that they
  are refused (vector `0x800`).
- Interrupts and several processes do not exist yet; the model will need them
  at M2 and M5.
