# YAUNIX for 32-bit PowerPC. Everything built goes in build/.
CC      := clang --target=powerpc-unknown-elf
LD      := ld.lld
NM      := llvm-nm
QEMU    := qemu-system-ppc
B       := build

CFLAGS  := -mcpu=7450 -mno-altivec -msoft-float -ffreestanding -nostdlibinc \
           -ffunction-sections -fdata-sections -fno-pic -fno-stack-protector \
           -fno-optimize-sibling-calls -O2 -Wall -Wextra \
           -Ikernel/include -Ikernel/include/yaunix -Ikernel/arch/ppc -Iabi -I$(B)
LDFLAGS := -m elf32ppc -static --gc-sections

# Two programs in one image. The kernel proper is linked at its final virtual
# address (KERNEL_BASE and up) and built first as a flat binary. The boot stage
# talks to Open Firmware at its physical address, carries the kernel as a blob,
# and switches to it. Addresses are in kernel/arch/ppc/layout.h.
KSRCS := arch/ppc/head.S arch/ppc/exc.S arch/ppc/usermode.S arch/ppc/trap.c arch/ppc/vm.c \
         core/main.c core/printk.c core/console.c core/panic.c \
         core/proc.c core/syscall.c core/uaccess.c core/fuzz.c core/elf.c core/exec.c \
         mm/pmm.c mm/kheap.c mm/linkedlist.c \
         fs/ramfs.c fs/vfs.c fs/initrd.c fs/initrd_blob.S \
         drivers/fb.c drivers/font.c drivers/usb.c \
         lib/string.c
BSRCS := arch/ppc/boot/start.S arch/ppc/boot/mmu.S arch/ppc/boot/boot.c \
         arch/ppc/of.c arch/ppc/of_tree.c
OBJ    = $(addprefix $(B)/,$(addsuffix .o,$(basename $(1))))
KOBJS := $(call OBJ,$(KSRCS))
BOBJS := $(call OBJ,$(BSRCS))

all: $(B)/yaunix.elf $(B)/yaunix-qemu.elf

$(B)/%.o: kernel/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(B)/%.o: kernel/%.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# The user programs: static, soft-float, no libc (docs/USER.md section 8), and the
# RAM disk that holds them. The RAM disk is linked into the kernel image.
UCFLAGS := -mcpu=7400 -mno-altivec -msoft-float -ffreestanding -nostdlib -nostdlibinc \
           -fno-pic -fno-stack-protector -O2 -Wall -Wextra -Iabi
UPROGS  := init fault badptr illegal
UELFS   := $(addprefix $(B)/user/,$(addsuffix .elf,$(UPROGS)))
$(B)/user/crt0.o: user/crt0.S
	@mkdir -p $(@D)
	$(CC) $(UCFLAGS) -c $< -o $@
define UPROG
$(B)/user/$(1).elf: user/$(1)/$(1).c user/sys.h user/user.ld $(B)/user/crt0.o
	@mkdir -p $$(@D)
	$(CC) $(UCFLAGS) -c $$< -o $(B)/user/$(1).o
	$(LD) -m elf32ppc -static -z max-page-size=4096 -T user/user.ld $(B)/user/crt0.o $(B)/user/$(1).o -o $$@
endef
$(foreach p,$(UPROGS),$(eval $(call UPROG,$(p))))
INITRD_FILES := $(shell find initrd-root -type f 2>/dev/null)
$(B)/initrd.cpio: tools/mkinitrd.py $(INITRD_FILES) $(UELFS)
	rm -rf $(B)/initrd-root
	mkdir -p $(B)/initrd-root/bin
	cp -r initrd-root/. $(B)/initrd-root/
	cp $(B)/user/init.elf $(B)/initrd-root/init
	for p in $(filter-out init,$(UPROGS)); do cp $(B)/user/$$p.elf $(B)/initrd-root/bin/$$p; done
	python3 tools/mkinitrd.py $(B)/initrd-root $@
$(B)/fs/initrd_blob.o: $(B)/initrd.cpio

# Rewritten only when the commit changes, so `ver` is right without extra rebuilds.
VERSION := $(shell git describe --always --dirty 2>/dev/null || echo unknown)
$(B)/version.h: FORCE
	@mkdir -p $(@D)
	@echo '#define YAUNIX_VERSION "$(VERSION)"' > $@.tmp
	@cmp -s $@.tmp $@ || cp $@.tmp $@
	@rm -f $@.tmp
FORCE:
$(B)/core/main.o: $(B)/version.h

# Linker scripts go through the C preprocessor to share layout.h.
$(B)/%.ld: kernel/arch/ppc/%.ld.in kernel/arch/ppc/layout.h
	@mkdir -p $(@D)
	$(CC) -E -P -x c -D__ASSEMBLER__ -Ikernel/arch/ppc $< -o $@

# Link once with an empty symbol table to learn the addresses, then again with
# the real one. The table sits after the code, so the code does not move.
KSYMS := kernel/arch/ppc/ksyms.sh
$(B)/ksyms-empty.S: $(KSYMS)
	@mkdir -p $(@D)
	sh $(KSYMS) < /dev/null > $@
$(B)/ksyms.S: $(KOBJS) $(B)/ksyms-empty.o $(B)/kernel.ld $(KSYMS)
	$(LD) $(LDFLAGS) -T $(B)/kernel.ld $(KOBJS) $(B)/ksyms-empty.o -o $(B)/ksyms.tmp
	$(NM) -n $(B)/ksyms.tmp | sh $(KSYMS) > $@
$(B)/ksyms-empty.o $(B)/ksyms.o: %.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/kernel.elf: $(KOBJS) $(B)/ksyms.o $(B)/kernel.ld
	$(LD) $(LDFLAGS) -T $(B)/kernel.ld $(KOBJS) $(B)/ksyms.o -o $@
$(B)/kernel.bin: $(B)/kernel.elf
	llvm-objcopy -O binary $< $@

# The firmware must see the kernel's .bss as part of the image, so size it.
KBSS = $$(( 0x$$($(NM) $(B)/kernel.elf | awk '$$3=="_end"{print $$1}') - \
            0x$$($(NM) $(B)/kernel.elf | awk '$$3=="_start"{print $$1}') - \
            $$(stat -c %s $(B)/kernel.bin) ))

$(B)/arch/ppc/boot/kblob.o: kernel/arch/ppc/boot/kblob.S $(B)/kernel.bin
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/yaunix.elf: $(BOBJS) $(B)/arch/ppc/boot/kblob.o $(B)/boot.ld
	$(LD) $(LDFLAGS) -T $(B)/boot.ld --defsym=KERNEL_BSS_SIZE="$(KBSS)" $(BOBJS) $(B)/arch/ppc/boot/kblob.o -o $@

# QEMU's -kernel relocates by physical address, so give it load address 0.
$(B)/boot-qemu.ld: $(B)/boot.ld
	sed 's/\.text *: *{/.text : AT(0) {/' $< > $@
$(B)/yaunix-qemu.elf: $(BOBJS) $(B)/arch/ppc/boot/kblob.o $(B)/boot-qemu.ld
	$(LD) $(LDFLAGS) -T $(B)/boot-qemu.ld --defsym=KERNEL_BSS_SIZE="$(KBSS)" $(BOBJS) $(B)/arch/ppc/boot/kblob.o -o $@

run: $(B)/yaunix-qemu.elf
	$(QEMU) -M mac99,via=pmu -cpu g4 -m 256 -kernel $<
test: all
	python3 tests/boot_test.py
clean:
	rm -rf $(B)

-include $(KOBJS:.o=.d) $(BOBJS:.o=.d)
.PHONY: all run test clean FORCE
