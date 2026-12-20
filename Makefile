# YAUNIX for 32-bit PowerPC. Everything built goes in build/.
CC      := clang --target=powerpc-unknown-elf
LD      := ld.lld
NM      := llvm-nm
QEMU    := qemu-system-ppc
B       := build

CFLAGS  := -mcpu=7450 -mno-altivec -msoft-float -ffreestanding -nostdlibinc \
           -ffunction-sections -fdata-sections -fno-pic -fno-stack-protector \
           -fno-optimize-sibling-calls -O2 -Wall -Wextra \
           -Ikernel/include -Ikernel/include/yaunix -Ikernel/arch/ppc -I$(B)
LDFLAGS := -m elf32ppc -static --gc-sections

# Add new kernel files here.
SRCS := arch/ppc/boot/start.S arch/ppc/boot/mmu.S arch/ppc/of.c arch/ppc/of_tree.c arch/ppc/trap.c \
        core/main.c core/printk.c core/panic.c \
        mm/pmm.c mm/kheap.c mm/linkedlist.c \
        fs/ramfs.c fs/vfs.c \
        drivers/fb.c drivers/font.c drivers/usb.c \
        lib/string.c
OBJS := $(addprefix $(B)/,$(addsuffix .o,$(basename $(SRCS))))

all: $(B)/yaunix.elf $(B)/yaunix-qemu.elf

$(B)/%.o: kernel/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(B)/%.o: kernel/%.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# Rewritten only when the commit changes, so `ver` is right without extra rebuilds.
VERSION := $(shell git describe --always --dirty 2>/dev/null || echo unknown)
$(B)/version.h: FORCE
	@mkdir -p $(@D)
	@echo '#define YAUNIX_VERSION "$(VERSION)"' > $@.tmp
	@cmp -s $@.tmp $@ || cp $@.tmp $@
	@rm -f $@.tmp
FORCE:
$(B)/core/main.o: $(B)/version.h

# Link once with an empty symbol table to learn the addresses, then again with
# the real one. The table sits after the code, so the code does not move.
KSYMS := kernel/arch/ppc/ksyms.sh
LDS   := kernel/arch/ppc/linker.ld
$(B)/ksyms-empty.S: $(KSYMS)
	@mkdir -p $(@D)
	sh $(KSYMS) < /dev/null > $@
$(B)/ksyms.S: $(OBJS) $(B)/ksyms-empty.o $(LDS) $(KSYMS)
	$(LD) $(LDFLAGS) -T $(LDS) $(OBJS) $(B)/ksyms-empty.o -o $(B)/ksyms.tmp
	$(NM) -n $(B)/ksyms.tmp | sh $(KSYMS) > $@
$(B)/ksyms-empty.o $(B)/ksyms.o: %.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/yaunix.elf: $(OBJS) $(B)/ksyms.o $(LDS)
	$(LD) $(LDFLAGS) -T $(LDS) $(OBJS) $(B)/ksyms.o -o $@

# QEMU's -kernel relocates by physical address, so give it load address 0.
$(B)/qemu.ld: $(LDS)
	@mkdir -p $(@D)
	sed 's/\.text   : {/.text   : AT(0) {/' $< > $@
$(B)/yaunix-qemu.elf: $(OBJS) $(B)/ksyms.o $(B)/qemu.ld
	$(LD) $(LDFLAGS) -T $(B)/qemu.ld $(OBJS) $(B)/ksyms.o -o $@

run: $(B)/yaunix-qemu.elf
	$(QEMU) -M mac99 -cpu g4 -m 256 -nographic -kernel $<
test: all
	python3 tests/boot_test.py
clean:
	rm -rf $(B)

-include $(OBJS:.o=.d)
.PHONY: all run test clean FORCE
