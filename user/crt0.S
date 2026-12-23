/* Program entry. The kernel gives r1 (16-byte aligned, pointing at argc) and
 * r3 = argc, r4 = argv, r5 = envp, so main(argc, argv, envp) gets them as they
 * are. Whatever main returns is the exit status. */
    .section .text.start, "ax"
    .globl _start
_start:
    li      0, 0
    stwu    1, -16(1)          /* a frame with a NULL back chain */
    stw     0, 0(1)
    bl      main
    li      0, 1               /* exit(r3) */
    sc
1:  b       1b
