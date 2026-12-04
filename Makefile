# EnoaOS build
#   make          -> build/enoaos.img (FAT, bootable via UEFI)
#   make run      -> boot in QEMU (OVMF), serial log in terminal
#   make debug    -> QEMU paused, waiting for gdb on :1234

BUILD   := build
CXX     := clang++
NASM    := nasm
LD      := ld.lld
LLDLINK := lld-link

OVMF_CODE ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS ?= /usr/share/OVMF/OVMF_VARS_4M.fd
QEMU      ?= qemu-system-x86_64
QEMUFLAGS ?= -machine q35 -m 256M -serial stdio -no-reboot

COMMON_FLAGS := -std=c++20 -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
                -fno-threadsafe-statics -mno-red-zone -O2 -g -Wall -Wextra -Wno-unused-parameter

# ---- bootloader: PE32+ UEFI application ----
BOOT_CXXFLAGS := $(COMMON_FLAGS) -target x86_64-unknown-windows -fshort-wchar -mno-stack-arg-probe
BOOT_SRC := boot/main.cpp
BOOT_EFI := $(BUILD)/BOOTX64.EFI

# ---- kernel: ELF64, higher half ----
KERNEL_CXXFLAGS := $(COMMON_FLAGS) -target x86_64-unknown-none-elf -mcmodel=kernel -fno-pic -fno-pie \
                   -mgeneral-regs-only -fno-omit-frame-pointer -Ikernel -I$(BUILD)/gen
KERNEL_CPP := $(shell find kernel -name '*.cpp')
KERNEL_ASM := $(shell find kernel -name '*.asm')
KERNEL_OBJ := $(KERNEL_CPP:%.cpp=$(BUILD)/%.o) $(KERNEL_ASM:%.asm=$(BUILD)/%.asm.o)
KERNEL_ELF := $(BUILD)/kernel.elf
FONT_INC   := $(BUILD)/gen/font8x16.inc
FONT_TTF   ?= /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf

# ---- user programs: static ELF64, embedded into the kernel ----
USER_PROGS    := hello bounce primes crash spawner
USER_CXXFLAGS := $(COMMON_FLAGS) -target x86_64-unknown-none-elf -fno-pic -fno-pie -mgeneral-regs-only
USER_LIB_OBJ  := $(BUILD)/user/lib/enoa.o $(BUILD)/user/lib/crt0.o
USER_ELFS     := $(USER_PROGS:%=$(BUILD)/user/%.elf)
USER_BLOBS    := $(BUILD)/gen/user_blobs.o

IMG := $(BUILD)/enoaos.img

.PHONY: all run debug clean
all: $(IMG)

$(BOOT_EFI): $(BOOT_SRC) boot/efi.h common/bootinfo.h
	@mkdir -p $(dir $@)
	$(CXX) $(BOOT_CXXFLAGS) -c $(BOOT_SRC) -o $(BUILD)/boot.obj
	$(LLDLINK) /subsystem:efi_application /entry:efi_main /nodefaultlib /out:$@ $(BUILD)/boot.obj

$(FONT_INC): tools/mkfont.py
	@mkdir -p $(dir $@)
	python3 tools/mkfont.py $(FONT_TTF) $@

$(BUILD)/kernel/%.o: kernel/%.cpp $(FONT_INC)
	@mkdir -p $(dir $@)
	$(CXX) $(KERNEL_CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/kernel/%.asm.o: kernel/%.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 -g $< -o $@

$(BUILD)/user/lib/enoa.o: user/lib/enoa.cpp user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(BUILD)/user/lib/crt0.o: user/lib/crt0.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 $< -o $@

$(BUILD)/user/%.o: user/%.cpp user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(BUILD)/user/%.elf: $(BUILD)/user/%.o $(USER_LIB_OBJ) user/linker.ld
	$(LD) -T user/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(USER_LIB_OBJ) $<

$(BUILD)/gen/user_blobs.asm: Makefile
	@mkdir -p $(dir $@)
	@{ echo 'section .rodata'; echo 'align 8'; \
	   echo 'global user_blob_count, user_blob_start, user_blob_end, user_blob_name'; \
	   echo 'user_blob_count: dq $(words $(USER_PROGS))'; \
	   echo 'user_blob_start:'; for p in $(USER_PROGS); do echo "  dq blob_$$p"; done; \
	   echo 'user_blob_end:';   for p in $(USER_PROGS); do echo "  dq blob_$${p}_end"; done; \
	   echo 'user_blob_name:';  for p in $(USER_PROGS); do echo "  dq name_$$p"; done; \
	   for p in $(USER_PROGS); do echo "name_$$p: db \"$$p\", 0"; done; \
	   for p in $(USER_PROGS); do echo 'align 16'; echo "blob_$$p: incbin \"$(BUILD)/user/$$p.elf\""; echo "blob_$${p}_end:"; done; \
	   echo 'section .note.GNU-stack noalloc noexec nowrite progbits'; } > $@

$(USER_BLOBS): $(BUILD)/gen/user_blobs.asm $(USER_ELFS)
	$(NASM) -f elf64 $< -o $@

$(KERNEL_ELF): $(KERNEL_OBJ) $(USER_BLOBS) kernel/linker.ld
	$(LD) -T kernel/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(KERNEL_OBJ) $(USER_BLOBS)

$(IMG): $(BOOT_EFI) $(KERNEL_ELF)
	rm -f $@
	dd if=/dev/zero of=$@ bs=1M count=64 status=none
	mkfs.fat -F 32 -n ENOAOS $@ >/dev/null
	mmd   -i $@ ::/EFI ::/EFI/BOOT ::/EnoaOS
	mcopy -i $@ $(BOOT_EFI) ::/EFI/BOOT/BOOTX64.EFI
	mcopy -i $@ $(KERNEL_ELF) ::/EnoaOS/kernel.elf
	@echo "==> $@ hotovo"

$(BUILD)/OVMF_VARS.fd:
	cp $(OVMF_VARS) $@

run: $(IMG) $(BUILD)/OVMF_VARS.fd
	$(QEMU) $(QEMUFLAGS) \
	  -drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,file=$(BUILD)/OVMF_VARS.fd \
	  -drive format=raw,file=$(IMG)

debug: QEMUFLAGS += -s -S
debug: run

clean:
	rm -rf $(BUILD)

-include $(KERNEL_OBJ:.o=.d)
.SECONDARY:
