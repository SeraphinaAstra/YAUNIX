CC      = clang --target=powerpc-unknown-elf
CFLAGS  = -mcpu=7450 -mno-altivec -msoft-float -ffreestanding -ffunction-sections -fdata-sections -fno-pic -fno-stack-protector -fno-optimize-sibling-calls -O2 -Wall -Wextra
LD      = ld.lld
LDFLAGS = -m elf32ppc -static --gc-sections -T linker.ld
OBJS    = boot/start.o boot/mmu.o of.o main.o fb.o trap.o font.o kheap.o linkedlist.o ramfs.o vfs.o string.o usb.o \
          printk.o panic.o pmm.o

all: yaunix.elf yaunix-qemu.elf

# Link once with an empty symbol table to learn the addresses, then again with
# the real one. The table sits after the code, so the code does not move.
NM      = llvm-nm
ksyms-empty.S: ksyms.sh
	sh ksyms.sh < /dev/null > $@
ksyms.S: $(OBJS) ksyms-empty.o linker.ld ksyms.sh
	$(LD) $(LDFLAGS) $(OBJS) ksyms-empty.o -o ksyms.tmp
	$(NM) -n ksyms.tmp | sh ksyms.sh > $@
ksyms-empty.o ksyms.o: %.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@
# Rewritten only when the commit changes, so `ver` is right without extra rebuilds.
VERSION := $(shell git describe --always --dirty 2>/dev/null || echo unknown)
version.h: FORCE
	@echo '#define YAUNIX_VERSION "$(VERSION)"' > version.tmp
	@cmp -s version.tmp $@ || cp version.tmp $@
	@rm -f version.tmp
FORCE:
main.o: version.h
yaunix.elf: $(OBJS) ksyms.o linker.ld
	$(LD) $(LDFLAGS) $(OBJS) ksyms.o -o $@
$(OBJS): of.h fb.h trap.h kheap.h ramfs.h usb.h printk.h panic.h pmm.h
# yanix code is built against its own headers and vendored newlib ones
YINC = -nostdlibinc -Iinclude -I../../include -isystem ../../../sysroot/usr/include -I../../../external -I../..
ramfs.o: ramfs.c
	$(CC) $(CFLAGS) $(YINC) -c $< -o $@
vfs.o: ../../fs/vfs/vfs.c
	$(CC) $(CFLAGS) $(YINC) -c $< -o $@
string.o: ../../libk/string/string.c
	$(CC) $(CFLAGS) $(YINC) -fno-builtin -c $< -o $@
kheap.o: kheap.c
	$(CC) $(CFLAGS) $(YINC) -c $< -o $@
linkedlist.o: ../../mm/linkedlist.c
	$(CC) $(CFLAGS) $(YINC) -c $< -o $@
font.o: ../../drivers/video/font.c
	$(CC) $(CFLAGS) -c $< -o $@
# QEMU's -kernel relocates by physical address, so its copy needs a load address of 0.
# Use yaunix.elf (not this one) on real hardware.
qemu.ld: linker.ld
	sed 's/\.text   : {/.text   : AT(0) {/' linker.ld > $@
yaunix-qemu.elf: $(OBJS) ksyms.o qemu.ld
	$(LD) -m elf32ppc -static --gc-sections -T qemu.ld $(OBJS) ksyms.o -o $@

run: yaunix-qemu.elf
	qemu-system-ppc -M mac99 -cpu g4 -m 256 -nographic -kernel yaunix-qemu.elf
clean:
	rm -f $(OBJS) yaunix.elf yaunix-qemu.elf qemu.ld ksyms.S ksyms.o ksyms-empty.S ksyms-empty.o ksyms.tmp version.h
.PHONY: all run clean
