CC      = clang --target=powerpc-unknown-elf
CFLAGS  = -mcpu=7450 -mno-altivec -msoft-float -ffreestanding -ffunction-sections -fdata-sections -fno-pic -fno-stack-protector -O2 -Wall -Wextra
LD      = ld.lld
LDFLAGS = -m elf32ppc -static --gc-sections -T linker.ld
OBJS    = boot/start.o boot/mmu.o of.o main.o fb.o trap.o font.o kheap.o linkedlist.o ramfs.o vfs.o string.o usb.o

all: yaunix.elf yaunix-qemu.elf

yaunix.elf: $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@
$(OBJS): of.h fb.h trap.h kheap.h ramfs.h usb.h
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
yaunix-qemu.elf: $(OBJS) qemu.ld
	$(LD) -m elf32ppc -static --gc-sections -T qemu.ld $(OBJS) -o $@

run: yaunix-qemu.elf
	qemu-system-ppc -M mac99 -cpu g4 -m 256 -nographic -kernel yaunix-qemu.elf
clean:
	rm -f $(OBJS) yaunix.elf yaunix-qemu.elf qemu.ld
.PHONY: all run clean
