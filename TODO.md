# TODO

The full plan is in [ROADMAP.md](ROADMAP.md). This file is the short list.

## Next

- [ ] Map the framebuffer and the USB registers with `vm_map` (uncached), then
      drop their BATs
- [ ] Growable kernel heap on the page allocator; guard pages under stacks
- [ ] Use RAM above 768 MB; reserved regions from the device tree

## Then

- [ ] Address spaces: segment registers per process, user mappings

- [ ] Full exception entry, decrementer tick, interrupt controller
- [ ] Context switch and scheduler

## Waiting on others

- [ ] mlibc PowerPC port: the pull request is open upstream, [managarm/mlibc#2025](https://github.com/managarm/mlibc/pull/2025).
      Until it is merged, use the fork `SeraphinaAstra/mlibc-ppc`, branch
      `ppc-upstream`. Nothing in the kernel depends on it before Phase 6, so
      this blocks nothing. Changes the reviewers ask for go on that branch.

## Can start early, on the PC

- [ ] Test PCC's PowerPC backend in cross mode

## Fix when touched

- [ ] Console scrolling
- [ ] USB key repeat and hot-plug
