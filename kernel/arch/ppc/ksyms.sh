#!/bin/sh
# Turn "llvm-nm -n" output on stdin into the kernel's symbol table (assembly).
awk '
BEGIN { n = 0 }
($2 == "t" || $2 == "T") && $3 !~ /^\./ && $3 != "_etext" {
    addr[n] = $1; name[n] = $3; n++
}
END {
    print "    .section .ksyms, \"a\""
    print "    .align 2"
    print "    .globl ksym_count, ksym_table"
    printf "ksym_count:\n    .long %d\nksym_table:\n", n
    for (i = 0; i < n; i++)
        printf "    .long 0x%s, .Ls%d\n", addr[i], i
    for (i = 0; i < n; i++)
        printf ".Ls%d:\n    .asciz \"%s\"\n", i, name[i]
}'
