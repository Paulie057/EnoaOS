# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# EnoaOS build
#   make          -> build/enoaos.img (FAT, bootable via UEFI)
#   make run      -> boot in QEMU (OVMF), serial log in terminal
#   make debug    -> QEMU paused, waiting for gdb on :1234
#   make test     -> headless boot smoke test (used by CI)

BUILD   := build
VERSION := $(shell cat VERSION)
CXX     := clang++
CC_USER := clang
STRIP   ?= $(shell command -v llvm-strip || echo strip)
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
KERNEL_CXXFLAGS := $(COMMON_FLAGS) -DENOA_VERSION='"$(VERSION)"' -target x86_64-unknown-none-elf -mcmodel=kernel -fno-pic -fno-pie \
                   -mgeneral-regs-only -fno-omit-frame-pointer -Ikernel -I$(BUILD)/gen
# The desktop (docs/DESKTOP_ARCHITECTURE.md) is linked into the kernel; desktop/sim is PC-only.
DESKTOP_CPP := $(shell find desktop -name '*.cpp' -not -path 'desktop/sim/*')
KERNEL_CPP := $(shell find kernel -name '*.cpp') $(DESKTOP_CPP)
KERNEL_ASM := $(shell find kernel -name '*.asm')
KERNEL_OBJ := $(KERNEL_CPP:%.cpp=$(BUILD)/%.o) $(KERNEL_ASM:%.asm=$(BUILD)/%.asm.o)
KERNEL_ELF := $(BUILD)/kernel.elf
# Freestanding IPv4 stack, pinned to the lwIP 2.2.1 release commit.
LWIP := $(BUILD)/lwip
LWIP_REV := 77dcd25a72509eb83f72b033d219b1d40cd8eb95
LWIP_STAMP := $(LWIP)/.enoa-$(LWIP_REV)
LWIP_UNITS := core/init core/def core/dns core/inet_chksum core/ip core/mem core/memp core/netif core/pbuf core/raw core/sys core/tcp core/tcp_in core/tcp_out core/timeouts core/udp core/ipv4/acd core/ipv4/dhcp core/ipv4/etharp core/ipv4/icmp core/ipv4/ip4 core/ipv4/ip4_addr core/ipv4/ip4_frag netif/ethernet
LWIP_INCLUDES := -Ikernel/net/port -I$(LWIP)/src/include
LWIP_OBJ := $(addprefix $(BUILD)/lwip-obj/,$(addsuffix .o,$(LWIP_UNITS)))
KERNEL_OBJ += $(LWIP_OBJ)
# TLS: BearSSL (MIT), pinned commit, built as a static library so only used code is linked.
BEARSSL     := $(BUILD)/bearssl
BEARSSL_REV := 7bea48e5e850ab4cafbe68d3765cdaba13a86d6f
BEARSSL_STAMP := $(BEARSSL)/.enoa-$(BEARSSL_REV)
BEARSSL_LIB := $(BUILD)/libbearssl.a
BEARSSL_DEFS := -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_POWER8=0 -DBR_RDRAND=0 -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 \
                -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0 -DBR_INT128=1
BEARSSL_INCLUDES := -Ikernel/net/port -I$(BEARSSL)/inc
# TinyCC (LGPL-2.1), pinned commit of the official mirror: the C compiler on EnoaOS.
TCC      := $(BUILD)/tinycc
TCC_REV  := 79ba990875c3c316f8cd06672896063e38f40887
TCC_STAMP := $(TCC)/.enoa-$(TCC_REV)
TCC_HOST := $(BUILD)/tcc-host
TCC_SYSROOT := $(STAGE)/lib/tcc
# Lua 5.4.7 (MIT), pinned release commit of the official repository.
LUA     := $(BUILD)/lua
LUA_REV := 1ab3208a1fceb12fca8f24ba57d6e13c5bff15e3
LUA_STAMP := $(LUA)/.enoa-$(LUA_REV)
LUA_UNITS := lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable \
             ltm lundump lvm lzio lauxlib lbaselib lcorolib ldblib liolib lmathlib loadlib loslib lstrlib ltablib \
             lutf8lib linit lua
LUA_OBJ := $(LUA_UNITS:%=$(BUILD)/lua-obj/%.o)
FONT_INC   := $(BUILD)/gen/font8x16.inc
FONT_TTF   ?= /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf

# ---- user programs: static ELF64, installed to /bin on the disk ----
USER_PROGS    := hello bounce primes crash spawner cat ls mandel fputest note ping fetch par memtest edit lua preview code tcc
BUNDLE_PROGS  := enoa
USER_ALL      := $(USER_PROGS) $(BUNDLE_PROGS)
USER_CXXFLAGS := $(COMMON_FLAGS) -target x86_64-unknown-none-elf -fno-pic -fno-pie
# C programs: EnoaOS libc (user/libc) on top of libenoa's allocator and printf engine
USER_CFLAGS   := -std=gnu11 -target x86_64-unknown-none-elf -ffreestanding -nostdlibinc -isystem user/libc/include \
                 -fno-pic -fno-pie -fno-stack-protector -mno-red-zone -O2 -g -Wall -Wextra -Wno-unused-parameter
LIBC_OBJ      := $(BUILD)/user/libc/libc.o $(BUILD)/user/libc/stdio.o $(BUILD)/user/libc/math.o $(BUILD)/user/libc/posix.o \
                 $(BUILD)/user/libc/setjmp.o $(BUILD)/user/libc/check.o
USER_LIB_OBJ  := $(BUILD)/user/lib/enoa.o $(BUILD)/user/lib/malloc.o $(BUILD)/user/lib/format.o $(BUILD)/user/lib/crt0.o
USER_ELFS     := $(USER_ALL:%=$(BUILD)/user/%.elf) $(BUILD)/user/hello32.elf $(BUILD)/user/demo32.elf

# ---- license verification key (32-byte raw Ed25519 public key) ----
LICENSE_PUBKEY ?= keys/dev/public.key
# Root certificates for HTTPS (Mozilla CA list as shipped by the build host)
CA_BUNDLE      ?= /etc/ssl/certs/ca-certificates.crt
# Online activation endpoint compiled into the kernel (can be overridden in /etc/activation-server)
ACTIVATION_URL ?= https://license.enoasoft.cz/v1/activate
KERNEL_CXXFLAGS += -DENOA_ACTIVATION_URL='"$(ACTIVATION_URL)"'
# Release catalog (docs/UPDATE_API.md); /etc/update-channel overrides it per machine
UPDATE_API_URL ?= https://api.enoaos.com/api/v1
KERNEL_CXXFLAGS += -DENOA_UPDATE_API_URL='"$(UPDATE_API_URL)"'
PUBKEY_INC     := $(BUILD)/gen/license_pubkey.inc
# Update packages are trusted through their own key (never the license key).
UPDATE_PUBKEY  ?= keys/dev/update/public.key
UPDATE_PUBKEY_INC := $(BUILD)/gen/update_pubkey.inc
SECURITY_DEFS_PUBKEY ?=
SECURITY_DEFS_KEY_INC := $(BUILD)/gen/security_defs_pubkey.inc
# Development keys are recognised by content (fingerprint), not by file name.
DEV_KEY_CHECK  := python3 tools/release-check.py is-dev
ifeq ($(shell $(DEV_KEY_CHECK) $(LICENSE_PUBKEY) && echo yes),yes)
KERNEL_CXXFLAGS += -DENOA_DEV_LICENSE_KEY=1
endif
ifeq ($(shell $(DEV_KEY_CHECK) $(UPDATE_PUBKEY) && echo yes),yes)
KERNEL_CXXFLAGS += -DENOA_DEV_UPDATE_KEY=1
endif

IMG := $(BUILD)/enoaos.img

.PHONY: all run run-iso debug test test-crypto test-license test-install test-desktop test-keymap iso vdi update clean help
all: $(IMG)

$(LWIP_STAMP):
	@mkdir -p $(LWIP)
	git -C $(LWIP) init -q
	git -C $(LWIP) fetch --depth 1 https://github.com/lwip-tcpip/lwip.git $(LWIP_REV)
	git -C $(LWIP) checkout -q --detach $(LWIP_REV)
	touch $@

$(BEARSSL_STAMP):
	@mkdir -p $(BEARSSL)
	git -C $(BEARSSL) init -q
	git -C $(BEARSSL) fetch -q --depth 1 https://www.bearssl.org/git/BearSSL $(BEARSSL_REV)
	git -C $(BEARSSL) checkout -q --detach $(BEARSSL_REV)
	touch $@

$(BEARSSL_LIB): $(BEARSSL_STAMP)
	@mkdir -p $(BUILD)/bearssl-obj
	@echo "  CC   BearSSL ($$(find $(BEARSSL)/src -name '*.c' | wc -l) files)"
	@set -e; for f in $$(find $(BEARSSL)/src -name '*.c'); do \
	  o=$(BUILD)/bearssl-obj/$$(echo $${f#$(BEARSSL)/src/} | tr / _ | sed 's/\.c$$/.o/'); \
	  $(LWIP_CC) $(LWIP_TARGET) -std=c11 -O2 -ffreestanding -fno-stack-protector -mno-red-zone -mgeneral-regs-only \
	    -mcmodel=kernel -fno-pic -fno-pie $(BEARSSL_DEFS) -I$(BEARSSL)/inc -I$(BEARSSL)/src -Ikernel/net/port -c $$f -o $$o; \
	done
	rm -f $@ && ar rcs $@ $(BUILD)/bearssl-obj/*.o

LWIP_CC ?= clang
LWIP_TARGET ?= -target x86_64-unknown-none-elf
$(LWIP_OBJ): $(BUILD)/lwip-obj/%.o: $(LWIP_STAMP) kernel/net/port/lwipopts.h
	@mkdir -p $(dir $@)
	$(LWIP_CC) $(LWIP_TARGET) -std=c11 -O2 -ffreestanding -fno-stack-protector -mno-red-zone -mgeneral-regs-only -mcmodel=kernel -fno-pic -fno-pie $(LWIP_INCLUDES) -MMD -MP -c $(LWIP)/src/$*.c -o $@

$(BUILD)/kernel/net/network.o: $(LWIP_STAMP)
$(BUILD)/kernel/net/network.o: KERNEL_CXXFLAGS += $(LWIP_INCLUDES)
$(BUILD)/kernel/net/stream.o: $(LWIP_STAMP)
$(BUILD)/kernel/net/stream.o: KERNEL_CXXFLAGS += $(LWIP_INCLUDES)
$(BUILD)/kernel/net/ping.o: $(LWIP_STAMP)
$(BUILD)/kernel/net/ping.o: KERNEL_CXXFLAGS += $(LWIP_INCLUDES)
$(BUILD)/kernel/net/tls.o: $(BEARSSL_STAMP)
$(BUILD)/kernel/net/tls.o: KERNEL_CXXFLAGS += $(BEARSSL_INCLUDES)

# Verified boot: the loader carries the boot public key and checks kernel.elf.sig
# and initrd.img.sig; the loader itself is signed for UEFI Secure Boot (db key).
BOOT_PUBKEY ?= keys/dev/boot/public.key
BOOT_KEY    ?= keys/dev/boot/private.pem
SB_DB_KEY   ?= keys/dev/secureboot/db.key
SB_DB_CERT  ?= keys/dev/secureboot/db.crt
SBSIGN      ?= $(shell command -v sbsign)
BOOT_PUBKEY_INC := $(BUILD)/gen/boot_pubkey.inc
BOOT_EFI_UNSIGNED := $(BUILD)/BOOTX64.unsigned.efi
$(BOOT_PUBKEY_INC): $(BOOT_PUBKEY)
	@mkdir -p $(dir $@)
	python3 -c "import sys; d=open(sys.argv[1],'rb').read(); assert len(d)==32, 'public key must be 32 raw bytes'; print(','.join('0x%02x'%b for b in d))" $< > $@
$(BOOT_EFI_UNSIGNED): $(BOOT_SRC) boot/efi.h boot/elf_check.h boot/memmap.h common/firmware_validation.h common/bootinfo.h common/bootstate.h common/boot_volume.h kernel/lib/ed25519.cpp kernel/lib/ed25519.h $(BOOT_PUBKEY_INC)
	@mkdir -p $(dir $@)
	$(CXX) $(BOOT_CXXFLAGS) -I$(BUILD)/gen -c $(BOOT_SRC) -o $(BUILD)/boot.obj
	$(CXX) $(BOOT_CXXFLAGS) -c kernel/lib/ed25519.cpp -o $(BUILD)/boot-ed25519.obj
	$(LLDLINK) /subsystem:efi_application /entry:efi_main /nodefaultlib /out:$@ $(BUILD)/boot.obj $(BUILD)/boot-ed25519.obj
$(BOOT_EFI): $(BOOT_EFI_UNSIGNED) $(SB_DB_KEY) $(SB_DB_CERT)
ifeq ($(SBSIGN),)
	@echo "  (sbsign not found: BOOTX64.EFI stays unsigned for Secure Boot; apt install sbsigntool)"
	cp $< $@
else
	$(SBSIGN) --key $(SB_DB_KEY) --cert $(SB_DB_CERT) --output $@ $< 2>&1 | grep -v "^Signing" || true
endif

ICON_INC := $(BUILD)/gen/desktop-icons.inc
UI_FONT_INC := $(BUILD)/gen/ui-font.inc
DISPLAY_FONT_INC := $(BUILD)/gen/display-font.inc
BODY_FONT_INC := $(BUILD)/gen/body-font.inc
DISPLAY_FONT_TTF ?= /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
UI_FONT_TTF ?= /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
$(DESKTOP_CPP:%.cpp=$(BUILD)/%.o) test-desktop test-windows test-dock desktop-sim-test desktop-sim-win: $(ICON_INC) $(UI_FONT_INC) $(DISPLAY_FONT_INC) $(BODY_FONT_INC)

$(UI_FONT_INC): tools/mkuifont.py tools/mkfont.py common/utf8.h
	@mkdir -p $(dir $@)
	python3 tools/mkuifont.py $(UI_FONT_TTF) $@

$(DISPLAY_FONT_INC): tools/mkdisplayfont.py tools/mkfont.py common/utf8.h
	@mkdir -p $(dir $@)
	python3 tools/mkdisplayfont.py $(DISPLAY_FONT_TTF) $@

$(BODY_FONT_INC): tools/mkdisplayfont.py tools/mkfont.py common/utf8.h
	@mkdir -p $(dir $@)
	python3 tools/mkdisplayfont.py $(UI_FONT_TTF) $@ 14

$(ICON_INC): tools/mkicons.py
	@mkdir -p $(dir $@)
	python3 tools/mkicons.py $@

$(FONT_INC): tools/mkfont.py common/utf8.h
	@mkdir -p $(dir $@)
	python3 tools/mkfont.py $(FONT_TTF) $@

$(PUBKEY_INC): $(LICENSE_PUBKEY)
	@mkdir -p $(dir $@)
	python3 -c "import sys; d=open(sys.argv[1],'rb').read(); assert len(d)==32, 'public key must be 32 raw bytes'; print(','.join('0x%02x'%b for b in d))" $< > $@
$(UPDATE_PUBKEY_INC): $(UPDATE_PUBKEY)
	@mkdir -p $(dir $@)
	python3 -c "import sys; d=open(sys.argv[1],'rb').read(); assert len(d)==32, 'public key must be 32 raw bytes'; print(','.join('0x%02x'%b for b in d))" $< > $@

.PHONY: force-security-key
force-security-key:
$(SECURITY_DEFS_KEY_INC): force-security-key tools/mk-security-key.py $(SECURITY_DEFS_PUBKEY)
	@mkdir -p $(dir $@)
	@python3 tools/mk-security-key.py "$(SECURITY_DEFS_PUBKEY)" "$(LICENSE_PUBKEY)" "$(UPDATE_PUBKEY)" "$(BOOT_PUBKEY)" > $@.tmp || { rm -f $@.tmp; exit 1; }
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv $@.tmp $@
$(BUILD)/kernel/shell.o: $(SECURITY_DEFS_KEY_INC)

$(BUILD)/kernel/%.o: kernel/%.cpp $(FONT_INC) $(PUBKEY_INC) $(UPDATE_PUBKEY_INC) VERSION
	@mkdir -p $(dir $@)
	$(CXX) $(KERNEL_CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/desktop/%.o: desktop/%.cpp $(FONT_INC) VERSION
	@mkdir -p $(dir $@)
	$(CXX) $(KERNEL_CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/kernel/%.asm.o: kernel/%.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 -g $< -o $@

$(BUILD)/user/lib/enoa.o: user/lib/enoa.cpp user/lib/enoa.h common/syscalls.h common/utf8.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(BUILD)/user/lib/format.o: user/lib/format.cpp user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(BUILD)/user/lib/malloc.o: user/lib/malloc.cpp user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(BUILD)/user/lib/crt0.o: user/lib/crt0.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 $< -o $@

$(BUILD)/user/libc/%.o: user/libc/src/%.c $(wildcard user/libc/include/*.h) user/libc/src/sys.h
	@mkdir -p $(dir $@)
	$(CC_USER) $(USER_CFLAGS) -c $< -o $@

$(BUILD)/user/libc/setjmp.o: user/libc/src/setjmp.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 $< -o $@

$(BUILD)/user/libc/check.o: user/libc/src/check.cpp user/libc/src/sys.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

$(TCC_STAMP):
	@mkdir -p $(TCC)
	git -C $(TCC) init -q
	git -C $(TCC) fetch -q --depth 1 https://github.com/TinyCC/tinycc.git $(TCC_REV)
	git -C $(TCC) checkout -q --detach $(TCC_REV)
	touch $@

# Host build of the same source: generates tccdefs_.h and builds libtcc1.a
# (TinyCC's runtime helpers, compiled by TinyCC itself).
$(TCC_HOST)/.done: $(TCC_STAMP)
	rm -rf $(TCC_HOST) && mkdir -p $(TCC_HOST)
	git -C $(TCC) archive $(TCC_REV) | tar -x -C $(TCC_HOST)
	cd $(TCC_HOST) && ./configure --prefix=/lib/tcc > /dev/null && $(MAKE) -s tcc libtcc1.a > /dev/null
	touch $@

$(BUILD)/user/tcc.o: $(TCC_HOST)/.done user/tcc/config.h $(wildcard user/libc/include/*.h user/libc/include/sys/*.h)
	@mkdir -p $(BUILD)/tcc-src
	git -C $(TCC) archive $(TCC_REV) | tar -x -C $(BUILD)/tcc-src
	cp $(TCC_HOST)/tccdefs_.h $(BUILD)/tcc-src/
	@echo "  CC   tinycc/tcc.c (EnoaOS)"
	@$(CC_USER) $(USER_CFLAGS) -w -Iuser/tcc -I$(BUILD)/tcc-src -DONE_SOURCE=1 -Dmain=__enoa_c_main -c $(BUILD)/tcc-src/tcc.c -o $@

$(BUILD)/user/tcc.elf: $(BUILD)/user/tcc.o $(LIBC_OBJ) $(BUILD)/user/libc/cstart.o $(USER_LIB_OBJ) user/linker.ld $(BUILD)/user/libc/tcc-sysroot.done
	$(LD) -T user/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(USER_LIB_OBJ) $(LIBC_OBJ) $(BUILD)/user/libc/cstart.o $(BUILD)/user/tcc.o

# What TinyCC finds on EnoaOS under /lib/tcc: headers, crt1.o, libc.a, libtcc1.a.
$(BUILD)/user/libc/crt1.o: user/libc/src/crt1.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 $< -o $@
$(BUILD)/user/libc/tcc-sysroot.done: $(TCC_HOST)/.done $(LIBC_OBJ) $(USER_LIB_OBJ) $(BUILD)/user/libc/crt1.o $(wildcard user/libc/include/*.h user/libc/include/sys/*.h user/libc/tcc-include/*.h)
	rm -rf $(BUILD)/tcc-sysroot && mkdir -p $(BUILD)/tcc-sysroot/include/sys $(BUILD)/tcc-sysroot/lib
	cp $(TCC_HOST)/include/*.h $(BUILD)/tcc-sysroot/include/
	cp user/libc/include/*.h $(BUILD)/tcc-sysroot/include/
	cp user/libc/include/sys/*.h $(BUILD)/tcc-sysroot/include/sys/
	cp user/libc/tcc-include/*.h $(BUILD)/tcc-sysroot/include/
	cp $(TCC_HOST)/libtcc1.a $(BUILD)/user/libc/crt1.o $(BUILD)/tcc-sysroot/lib/
	: > $(BUILD)/tcc-sysroot/lib/crti.o.s
	printf '' | $(NASM) -f elf64 -o $(BUILD)/tcc-sysroot/lib/crti.o /dev/stdin
	cp $(BUILD)/tcc-sysroot/lib/crti.o $(BUILD)/tcc-sysroot/lib/crtn.o
	rm -f $(BUILD)/tcc-sysroot/lib/crti.o.s
	rm -rf $(BUILD)/tcc-libc && mkdir -p $(BUILD)/tcc-libc
	for o in $(filter-out %/crt0.o %/check.o,$(LIBC_OBJ) $(USER_LIB_OBJ)); do $(STRIP) --strip-debug -o $(BUILD)/tcc-libc/$$(basename $$o) $$o; done
	cd $(BUILD)/tcc-libc && ar rcs ../tcc-sysroot/lib/libc.a *.o
	touch $@

$(LUA_STAMP):
	@mkdir -p $(LUA)
	git -C $(LUA) init -q
	git -C $(LUA) fetch -q --depth 1 https://github.com/lua/lua.git $(LUA_REV)
	git -C $(LUA) checkout -q --detach $(LUA_REV)
	touch $@

$(BUILD)/lua-obj/lua.o: EXTRA_LUA := -Dmain=__enoa_c_main
$(BUILD)/lua-obj/%.o: $(LUA_STAMP) $(wildcard user/libc/include/*.h)
	@mkdir -p $(dir $@)
	@echo "  CC   lua/$*.c"
	@$(CC_USER) $(USER_CFLAGS) -std=gnu99 -Wno-sign-compare -Wno-string-plus-int $(EXTRA_LUA) -c $(LUA)/$*.c -o $@

$(BUILD)/user/lua.elf: $(LUA_OBJ) $(LIBC_OBJ) $(BUILD)/user/libc/cstart.o $(USER_LIB_OBJ) user/linker.ld
	$(LD) -T user/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(USER_LIB_OBJ) $(LIBC_OBJ) $(BUILD)/user/libc/cstart.o $(LUA_OBJ)

$(BUILD)/user/%.o: user/%.cpp user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

# programs built on the shared text editor component
$(BUILD)/user/lib/textedit.o: user/lib/textedit.cpp user/lib/textedit.h user/lib/enoa.h common/syscalls.h
	@mkdir -p $(dir $@)
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD)/user/edit.o $(BUILD)/user/code.o: user/lib/textedit.h
$(BUILD)/user/edit.elf $(BUILD)/user/code.elf: $(BUILD)/user/%.elf: $(BUILD)/user/%.o $(BUILD)/user/lib/textedit.o $(USER_LIB_OBJ) user/linker.ld
	$(LD) -T user/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(USER_LIB_OBJ) $(BUILD)/user/lib/textedit.o $<

$(BUILD)/user/%.elf: $(BUILD)/user/%.o $(USER_LIB_OBJ) user/linker.ld
	$(LD) -T user/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(USER_LIB_OBJ) $<

$(KERNEL_ELF): $(KERNEL_OBJ) $(BEARSSL_LIB) kernel/linker.ld
	$(LD) -T kernel/linker.ld -nostdlib -static -z max-page-size=4096 -o $@ $(KERNEL_OBJ) $(BEARSSL_LIB)

# ---- system tree: everything that ends up on a disk, in the live image and in updates
STAGE := $(BUILD)/stage
$(BUILD)/user/compat32/crt0.o: user/compat32/crt0.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf32 $< -o $@

$(BUILD)/user/compat32/demo.o: user/compat32/demo.c user/compat32/enoa32.h
	@mkdir -p $(dir $@)
	$(CC_USER) -target i386-unknown-none-elf -std=c11 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-pic -fno-pie -c $< -o $@

$(BUILD)/user/demo32.elf: $(BUILD)/user/compat32/crt0.o $(BUILD)/user/compat32/demo.o
	$(LD) -m elf_i386 -nostdlib -static -z max-page-size=4096 -o $@ $^

$(BUILD)/user/hello32.elf: user/compat32/hello.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf32 $< -o $(BUILD)/user/hello32.o
	$(LD) -m elf_i386 -nostdlib -static -z max-page-size=4096 -o $@ $(BUILD)/user/hello32.o

$(STAGE)/.done: tools/mk-welcome.py $(BOOT_EFI) $(KERNEL_ELF) $(BOOT_KEY) tools/enoa-boot-sign.py SECURITY_VERSION $(USER_ELFS) $(shell find rootfs -type f) VERSION
	rm -rf $(STAGE) && mkdir -p $(STAGE)/EFI/BOOT $(STAGE)/EnoaOS $(STAGE)/bin $(STAGE)/etc
	cp -r rootfs/. $(STAGE)/
	python3 tools/mk-welcome.py $(STAGE)/system/audio/welcome.wav
	mkdir -p "$(STAGE)/Program Files" "$(STAGE)/Program Files (x86)" "$(STAGE)/ProgramData"
	cp $(LWIP)/COPYING $(STAGE)/system/lwip-license.txt
	cp $(BEARSSL)/LICENSE.txt $(STAGE)/system/bearssl-license.txt
	mkdir -p $(STAGE)/lib/tcc && cp -r $(BUILD)/tcc-sysroot/. $(STAGE)/lib/tcc/
	cp $(TCC)/COPYING $(STAGE)/system/tinycc-license.txt
	sed -n '/^\* Copyright (C) 1994/,/^\*\*\*\*/p' $(LUA)/lua.h | sed '$$d; s/^\* \{0,1\}//' > $(STAGE)/system/lua-license.txt
	mkdir -p $(STAGE)/system/ssl && cp $(CA_BUNDLE) $(STAGE)/system/ssl/ca-bundle.pem
	cp $(BOOT_EFI) $(STAGE)/EFI/BOOT/BOOTX64.EFI
	$(STRIP) --strip-debug -o $(STAGE)/EnoaOS/kernel.elf $(KERNEL_ELF)   # debug info stays in $(KERNEL_ELF) for gdb
	python3 tools/enoa-boot-sign.py sign --key $(BOOT_KEY) --kind kernel $(STAGE)/EnoaOS/kernel.elf
	for p in $(USER_PROGS); do $(STRIP) --strip-debug -o $(STAGE)/bin/$$p $(BUILD)/user/$$p.elf; done
	cp $(BUILD)/user/hello32.elf $(STAGE)/bin/hello32
	cp $(BUILD)/user/demo32.elf $(STAGE)/bin/demo32
	cp $(BUILD)/user/enoa.elf $(STAGE)/system/bundles/enoasoft/enoa
	printf 'NAME="EnoaOS"\nID=enoaos\nVERSION="%s"\nVERSION_CODENAME=Genesis\nPRETTY_NAME="EnoaOS %s"\nHOME_URL="https://github.com/Paulie057/EnoaOS"\n' $(VERSION) $(VERSION) > $(STAGE)/etc/os-release
	touch $@

# GPT disk, one EFI System Partition (FAT32) at 1 MiB holding the bootloader, kernel and /bin
ESP_IMG := $(BUILD)/esp.img
$(IMG): $(STAGE)/.done
	rm -f $@ $(ESP_IMG)
	mkfs.fat -C -F 32 -n ENOAOS $(ESP_IMG) 63488 >/dev/null
	cd $(STAGE) && mcopy -s -i ../esp.img ./* ::/
	dd if=/dev/zero of=$@ bs=1M count=64 status=none
	sgdisk -o -n 1:2048:+62M -t 1:ef00 -c 1:EnoaOS $@ >/dev/null
	dd if=$(ESP_IMG) of=$@ bs=512 seek=2048 conv=notrunc status=none
	@echo "==> $@ hotovo"

# ---- installer / live ISO (UEFI El Torito, also bootable from USB)
#   live.img     FAT32 RAM disk with the whole system (becomes / in live mode)
#   efiboot.img  El Torito EFI image: BOOTX64.EFI + kernel + live.img as initrd (< 32 MiB)
ISO      := $(BUILD)/enoaos-$(VERSION).iso
LIVE_IMG := $(BUILD)/live.img
EFIBOOT  := $(BUILD)/efiboot.img
BIOS_MSG := $(BUILD)/nouefi.bin
$(BIOS_MSG): boot/bios/nouefi.asm
	@mkdir -p $(dir $@)
	$(NASM) -f bin $< -o $@

iso: $(ISO)
$(ISO): $(STAGE)/.done $(BIOS_MSG)
	rm -f $(LIVE_IMG) $(EFIBOOT) $@
	mkfs.fat -C -F 32 -s 1 -n ENOALIVE $(LIVE_IMG) 20480 >/dev/null 2>&1
	cd $(STAGE) && mcopy -s -i ../live.img ./* ::/
	mmd -i $(LIVE_IMG) ::/mnt
	mkfs.fat -C -n ENOAEFI $(EFIBOOT) 24576 >/dev/null
	mmd   -i $(EFIBOOT) ::/EFI ::/EFI/BOOT ::/EnoaOS
	mcopy -i $(EFIBOOT) $(BOOT_EFI) ::/EFI/BOOT/BOOTX64.EFI
	mcopy -i $(EFIBOOT) $(STAGE)/EnoaOS/kernel.elf $(STAGE)/EnoaOS/kernel.elf.sig ::/EnoaOS/
	python3 tools/enoa-boot-sign.py sign --key $(BOOT_KEY) --kind initrd $(LIVE_IMG)
	mcopy -i $(EFIBOOT) $(LIVE_IMG) ::/EnoaOS/initrd.img
	mcopy -i $(EFIBOOT) $(LIVE_IMG).sig ::/EnoaOS/initrd.img.sig
	rm -rf $(BUILD)/isoroot && mkdir -p $(BUILD)/isoroot
	cp $(EFIBOOT) $(BUILD)/isoroot/efiboot.img
	cp $(BIOS_MSG) $(BUILD)/isoroot/nouefi.bin
	cp rootfs/readme.txt $(BUILD)/isoroot/README.TXT
	xorriso -as mkisofs -quiet -o $@ -V ENOAOS_$(subst .,_,$(VERSION)) -J -R \
	  -b nouefi.bin -no-emul-boot -boot-load-size 4 \
	  -eltorito-alt-boot -e efiboot.img -no-emul-boot -isohybrid-gpt-basdat $(BUILD)/isoroot
	@echo "==> $@ hotovo ($$(du -h $@ | cut -f1))"

# VirtualBox disk with EnoaOS preinstalled (alternative to installing from the ISO)
vdi: $(BUILD)/enoaos-$(VERSION).vdi
$(BUILD)/enoaos-$(VERSION).vdi: $(IMG)
	qemu-img convert -O vdi $(IMG) $@
	@echo "==> $@ hotovo"

# ---- signed update package
UPDATE_KEY ?= keys/dev/update/private.pem
UPDATE     := $(BUILD)/enoaos-$(VERSION).enu
update: $(UPDATE)
$(UPDATE): $(STAGE)/.done tools/enoa-update.py $(UPDATE_KEY)
	python3 tools/enoa-update.py build --key $(UPDATE_KEY) --version $(VERSION) --root $(STAGE) --out $@

# ---- public release: production keys only, checked before anything is built
# make release LICENSE_PUBKEY=... UPDATE_PUBKEY=... UPDATE_KEY=...   (docs/RELEASE.md)
RELEASE_DIR := $(BUILD)/release
# Release catalog entries (docs/UPDATE_API.md): where the files will be served and in which channel
RELEASE_CHANNEL  ?= stable
RELEASE_BASE_URL ?= https://download.enoaos.com
RELEASE_NOTES    ?=
CATALOG_ENTRY = python3 tools/release-catalog.py --version $(VERSION) --channel $(RELEASE_CHANNEL) \
	--base-url $(RELEASE_BASE_URL) --update-pub "$(UPDATE_PUBKEY)" --notes "$(RELEASE_NOTES)"
.PHONY: release release-preflight test-update-keys
release-preflight:
	@test -z "$(SECURITY_DEFS_PUBKEY)" || { echo 'Experimental Security definitions are not release-enabled'; exit 1; }
	python3 tools/release-check.py preflight --license-pub "$(LICENSE_PUBKEY)" --update-pub "$(UPDATE_PUBKEY)" --update-key "$(UPDATE_KEY)" \
	    --boot-pub "$(BOOT_PUBKEY)" --boot-key "$(BOOT_KEY)" --sb-db-cert "$(SB_DB_CERT)" --sb-db-key "$(SB_DB_KEY)"
release: release-preflight
	$(MAKE) iso update
	python3 tools/release-check.py scan $(BUILD)/enoaos-$(VERSION).iso --expect-update "$(UPDATE_PUBKEY)" --expect-license "$(LICENSE_PUBKEY)" --expect-boot "$(BOOT_PUBKEY)"
	sbverify --cert "$(SB_DB_CERT)" $(BOOT_EFI)
	python3 tools/enoa-update.py verify --pub "$(UPDATE_PUBKEY)" $(UPDATE)
	@mkdir -p $(RELEASE_DIR)
	cp $(BUILD)/enoaos-$(VERSION).iso $(UPDATE) $(RELEASE_DIR)/
	openssl x509 -in "$(SB_DB_CERT)" -outform DER -out $(RELEASE_DIR)/EnoaSoft-SecureBoot-db.cer
	cd $(RELEASE_DIR) && sha256sum enoaos-$(VERSION).iso enoaos-$(VERSION).enu EnoaSoft-SecureBoot-db.cer > SHA256SUMS
	$(CATALOG_ENTRY) $(RELEASE_DIR)/enoaos-$(VERSION).enu
	$(CATALOG_ENTRY) $(RELEASE_DIR)/enoaos-$(VERSION).iso
	@echo "==> release in $(RELEASE_DIR): upload the files to $(RELEASE_BASE_URL)/$(RELEASE_CHANNEL)/ and import *.catalog.json into the catalog"

# catalog entries for a development build (dev channel, development key): make catalog-dev
.PHONY: catalog-dev
catalog-dev: $(ISO) $(UPDATE)
	python3 tools/release-catalog.py --version $(VERSION) --channel dev --base-url $(RELEASE_BASE_URL) \
	  --update-pub "$(UPDATE_PUBKEY)" --notes "$(RELEASE_NOTES)" $(UPDATE)
	python3 tools/release-catalog.py --version $(VERSION) --channel dev --base-url $(RELEASE_BASE_URL) \
	  --update-pub "$(UPDATE_PUBKEY)" --notes "$(RELEASE_NOTES)" $(ISO)

test-update-keys: $(IMG) $(UPDATE)
	python3 scripts/update-keys-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS) $(STAGE) $(VERSION)

$(BUILD)/OVMF_VARS.fd:
	cp $(OVMF_VARS) $@

run: $(IMG) $(BUILD)/OVMF_VARS.fd
	$(QEMU) $(QEMUFLAGS) \
	  -drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,file=$(BUILD)/OVMF_VARS.fd \
	  -drive format=raw,file=$(IMG)

# boot the ISO like VirtualBox does: CD on the AHCI controller + an empty 2 GiB SATA disk
TARGET_DISK := $(BUILD)/target-disk.img
$(TARGET_DISK):
	qemu-img create -f raw $@ 2G >/dev/null
run-iso: $(ISO) $(TARGET_DISK) $(BUILD)/OVMF_VARS.fd
	$(QEMU) $(QEMUFLAGS) -m 512M \
	  -drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,file=$(BUILD)/OVMF_VARS.fd \
	  -drive format=raw,file=$(TARGET_DISK) -cdrom $(ISO) -boot order=d

debug: QEMUFLAGS += -s -S
debug: run

test: $(IMG)
	scripts/smoke-test.sh $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# ISO -> install -> first boot -> update -> rollback, all headless
test-install: $(ISO) $(UPDATE)
	scripts/install-test.sh $(ISO) $(UPDATE) $(OVMF_CODE) $(OVMF_VARS)

# SHA-512 + Ed25519 against independent implementations (needs: pip install cryptography)
test-crypto: tests/crypto_test.cpp kernel/lib/ed25519.cpp kernel/lib/ed25519.h
	@mkdir -p $(BUILD)/tests
	python3 tests/gen_vectors.py > $(BUILD)/tests/vectors.txt
	clang++ -std=c++20 -O2 -Wall -Wextra -o $(BUILD)/tests/crypto_test tests/crypto_test.cpp kernel/lib/ed25519.cpp
	$(BUILD)/tests/crypto_test $(BUILD)/tests/vectors.txt

# ---------------------------------------------------------- desktop simulator
# The real desktop code on the PC (docs/DESKTOP_ARCHITECTURE.md, desktop/README.md).
DESKTOP_SIM_SRC := desktop/sim/session.cpp $(DESKTOP_CPP) kernel/drivers/keymap.cpp
DESKTOP_SIM_GEN := $(FONT_INC) $(ICON_INC) $(UI_FONT_INC) $(DISPLAY_FONT_INC) $(BODY_FONT_INC)
MINGW_CXX ?= x86_64-w64-mingw32-g++
.PHONY: desktop-sim-test desktop-sim-win
desktop-sim-test: $(DESKTOP_SIM_GEN)
	@mkdir -p $(BUILD)/desktop-sim
	$(CXX) -std=c++20 -O1 -Wall -Wextra -I$(BUILD)/gen desktop/sim/sim_headless.cpp $(DESKTOP_SIM_SRC) -o $(BUILD)/desktop-sim/sim_headless
	$(BUILD)/desktop-sim/sim_headless $(BUILD)/desktop-sim/shots
desktop-sim-win: $(DESKTOP_SIM_GEN)
	@mkdir -p $(BUILD)/desktop-sim
	$(MINGW_CXX) -std=c++20 -O2 -municode -mwindows -static -I$(BUILD)/gen desktop/sim/sim_win32.cpp $(DESKTOP_SIM_SRC) \
	  -o $(BUILD)/desktop-sim/EnoaDesktop.exe -luser32 -lgdi32 -lshell32
	@echo "==> $(BUILD)/desktop-sim/EnoaDesktop.exe"

.PHONY: test-window-stack
test-window-stack:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/window_stack_test.cpp -o $(BUILD)/tests/window_stack_test
	$(BUILD)/tests/window_stack_test

.PHONY: test-window-geometry
test-window-geometry:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/window_geometry_test.cpp -o $(BUILD)/tests/window_geometry_test
	$(BUILD)/tests/window_geometry_test

.PHONY: test-assistant
test-assistant:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/assistant_test.cpp -o $(BUILD)/tests/assistant_test
	$(BUILD)/tests/assistant_test

.PHONY: test-elf-image
test-elf-image:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/elf_image_test.cpp -o $(BUILD)/tests/elf_image_test
	$(BUILD)/tests/elf_image_test

.PHONY: test-boot-volume
test-boot-volume:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/boot_volume_test.cpp -o $(BUILD)/tests/boot_volume_test
	$(BUILD)/tests/boot_volume_test

.PHONY: test-security-scan
test-security-scan:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra tests/security_scan_test.cpp kernel/lib/ed25519.cpp -o $(BUILD)/tests/security_scan_test
	$(BUILD)/tests/security_scan_test

.PHONY: test-pe-image
test-pe-image:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/pe_image_test.cpp -o $(BUILD)/tests/pe_image_test
	$(BUILD)/tests/pe_image_test

.PHONY: test-wav
test-wav:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/wav_pcm_test.cpp -o $(BUILD)/tests/wav_pcm_test
	$(BUILD)/tests/wav_pcm_test

# Host-side desktop rendering tests (no QEMU needed).
test-desktop: $(FONT_INC) test-exfat-entry test-exfat-stream test-pci-caps test-hda-probe test-ethernet-dma test-platform-acpi test-firmware-validation test-pci-config test-nvme-limits test-xhci-limits test-wallpaper-bmp test-window-stack test-window-geometry test-assistant test-elf-image test-pe-image test-wav test-security-scan test-boot-volume test-pci-config-smp test-network-pci test-acpi-shutdown test-i2c-hid test-dw-i2c test-security-defs test-product-code
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -I$(BUILD)/gen tests/desktop_test.cpp $(DESKTOP_CPP) -o $(BUILD)/tests/desktop_test
	$(BUILD)/tests/desktop_test

# Host-side PS/2 layout and UTF-8 tests.
test-keymap:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra tests/keymap_test.cpp kernel/drivers/keymap.cpp -o $(BUILD)/tests/keymap_test
	$(BUILD)/tests/keymap_test

# license tool round trip with the development key
# EnoaBoot's kernel ELF validation: host cases, then damaged kernels in QEMU
.PHONY: test-boot-elf
test-boot-elf: $(IMG) tests/elf_check_test.cpp boot/elf_check.h
	@mkdir -p $(BUILD)/tests
	clang++ -std=c++20 -O1 -Wall -Wextra -o $(BUILD)/tests/elf_check_test tests/elf_check_test.cpp
	$(BUILD)/tests/elf_check_test $(KERNEL_ELF)
	python3 scripts/elf-boot-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# start-up diagnostics: memory map conversion on the host, phases + kernel acknowledgement in QEMU
.PHONY: test-boot-diag
test-boot-diag: $(IMG) tests/memmap_test.cpp boot/memmap.h
	@mkdir -p $(BUILD)/tests
	clang++ -std=c++20 -O1 -Wall -Wextra -o $(BUILD)/tests/memmap_test tests/memmap_test.cpp
	$(BUILD)/tests/memmap_test
	python3 scripts/boot-diag-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# A/B updates: boot state on the host, then the update flow and power loss at every phase in QEMU
.PHONY: test-secure-boot
# verified boot with Secure Boot on (OVMF secboot + development PK/KEK/db; needs sbsign, virt-fw-vars)
OVMF_SECBOOT_CODE ?= /usr/share/OVMF/OVMF_CODE_4M.secboot.fd
OVMF_VARS_TEMPLATE ?= /usr/share/OVMF/OVMF_VARS_4M.fd
test-secure-boot: $(IMG) $(ISO)
	python3 scripts/secure-boot-test.py $(IMG) $(LIVE_IMG) $(BOOT_EFI_UNSIGNED) $(OVMF_SECBOOT_CODE) $(OVMF_VARS_TEMPLATE) $(OVMF_CODE)

.PHONY: test-ab-update
test-ab-update: $(IMG) $(STAGE)/.done tests/bootstate_test.cpp common/bootstate.h
	@mkdir -p $(BUILD)/tests
	clang++ -std=c++20 -O1 -Wall -Wextra -o $(BUILD)/tests/bootstate_test tests/bootstate_test.cpp
	$(BUILD)/tests/bootstate_test
	python3 scripts/ab-update-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS) $(STAGE) flow
	python3 scripts/ab-update-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS) $(STAGE) power

test-license:
	scripts/license-test.sh

clean:
	rm -rf $(BUILD)

help:
	@echo "EnoaOS build targets:"
	@echo "  make          build $(IMG)"
	@echo "  make run      boot in QEMU (serial log on stdout)"
	@echo "  make debug    boot paused, gdb on :1234"
	@echo "  make iso      installer/live ISO for VirtualBox: $(BUILD)/enoaos-$(VERSION).iso"
	@echo "  make run-iso  boot the ISO in QEMU with an empty target disk"
	@echo "  make vdi      VirtualBox disk with EnoaOS preinstalled"
	@echo "  make update   signed update package $(BUILD)/enoaos-$(VERSION).enu"
	@echo "  make test     headless boot smoke test"
	@echo "  make test-install  ISO install + update + rollback in QEMU"
	@echo "  make test-crypto   SHA-512/Ed25519 vectors (needs python3 cryptography)"
	@echo "  make test-license  license tool round trip"
	@echo "  make test-desktop  desktop framebuffer bounds, restore and scrolling"
	@echo "  make test-keymap  CZ/US scancodes, modifiers, dead keys and UTF-8"
	@echo "  make test-edit    full-screen editor in QEMU"
	@echo "  make test-lua     Lua 5.4 + libc: REPL and the official test suite in QEMU"
	@echo "  make clean    remove $(BUILD)/ (resets the disk image)"
	@echo "Variables: OVMF_CODE OVMF_VARS QEMU QEMUFLAGS FONT_TTF LICENSE_PUBKEY UPDATE_PUBKEY UPDATE_KEY"
	@echo "Release:   make release (production keys only, docs/RELEASE.md)"


-include $(KERNEL_OBJ:.o=.d)
.SECONDARY:

test-mouse:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 tests/mouse_test.cpp -o $(BUILD)/tests/mouse_test
	$(BUILD)/tests/mouse_test

test-windows: $(FONT_INC)
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -I$(BUILD)/gen tests/window_test.cpp $(DESKTOP_CPP) -o $(BUILD)/tests/window_test
	$(BUILD)/tests/window_test
	$(CXX) -std=c++20 -O2 -DENOA_HOST_TEST tests/exclusive_test.cpp kernel/fs/vfs.cpp -o $(BUILD)/tests/exclusive_test
	$(BUILD)/tests/exclusive_test

test-dock: $(FONT_INC)
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -I$(BUILD)/gen tests/dock_test.cpp $(DESKTOP_CPP) -o $(BUILD)/tests/dock_test
	$(BUILD)/tests/dock_test

.PHONY: test-web test-network test-online test-update-online test-sockets test-usb test-pc test-exfat test-smp test-edit test-lua
# full-screen editor: typing, auto-indent, cut/paste/undo, find, go to line, save
test-edit: $(IMG)
	python3 scripts/edit-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)
# Lua + libc: feature script vs. a host build, REPL line editing, official test suite
test-lua: $(IMG)
	python3 scripts/lua-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS) $(LUA)
# four CPU cores: start-up, parallel user programs, kernel work alongside
test-smp: $(IMG)
	python3 scripts/smp-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# exFAT USB stick: read, write, append, copy, mkdir, grow, delete; checked by fsck.exfat
test-exfat: $(IMG)
	python3 scripts/exfat-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# modern PC: no PS/2, USB keyboard, install from ISO to NVMe next to a foreign FAT32 disk
test-pc: iso
	scripts/pc-test.sh $(ISO) $(OVMF_CODE) $(OVMF_VARS)

# USB keyboard + mouse on a machine without PS/2, hot-plug
test-usb: $(IMG)
	python3 scripts/usb-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# socket system calls: ping + fetch (HTTP/HTTPS) from user programs
test-sockets: $(IMG)
	python3 scripts/socket-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

# channel.json over HTTPS -> download -> verify -> stage -> pre-login install
test-update-online: $(IMG)
	python3 scripts/update-online-test.py $(IMG) $(STAGE) $(OVMF_CODE) $(OVMF_VARS)

# HTTPS (BearSSL) + online activation with seat limits, over the AMD PCnet NIC
test-online: $(IMG)
	python3 scripts/online-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

test-web:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 tests/web_test.cpp kernel/net/web.cpp -o $(BUILD)/tests/web_test
	$(BUILD)/tests/web_test

test-network: $(ISO)
	python3 scripts/network-test.py $(ISO)

.PHONY: test-protect
# programs and shell file commands cannot change protected system data
test-protect: $(IMG)
	python3 scripts/protect-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

.PHONY: test-code
test-code: $(IMG)
	python3 scripts/code-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

.PHONY: test-tcc
test-tcc: $(IMG)
	python3 scripts/tcc-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

.PHONY: test-preview
test-preview: $(IMG)
	python3 scripts/preview-test.py $(IMG) $(OVMF_CODE) $(OVMF_VARS)

.PHONY: test-guides
test-guides: $(ISO)
	bash scripts/guides-test.sh $(ISO) $(OVMF_CODE) $(OVMF_VARS)

.PHONY: test-wallpaper-bmp
test-wallpaper-bmp:
	mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra tests/wallpaper_bmp_test.cpp -o $(BUILD)/tests/wallpaper_bmp_test
	$(BUILD)/tests/wallpaper_bmp_test

.PHONY: test-firmware-validation
test-firmware-validation:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/firmware_validation_test.cpp -o $(BUILD)/tests/firmware_validation_test
	$(BUILD)/tests/firmware_validation_test

.PHONY: test-pci-config
test-pci-config:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/pci_config_test.cpp -o $(BUILD)/tests/pci_config_test
	$(BUILD)/tests/pci_config_test

.PHONY: test-nvme-limits
test-nvme-limits:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/nvme_limits_test.cpp -o $(BUILD)/tests/nvme_limits_test
	$(BUILD)/tests/nvme_limits_test

.PHONY: test-xhci-limits
test-xhci-limits:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/xhci_limits_test.cpp -o $(BUILD)/tests/xhci_limits_test
	$(BUILD)/tests/xhci_limits_test

.PHONY: test-platform-acpi
test-platform-acpi:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/platform_acpi_test.cpp -o $(BUILD)/tests/platform_acpi_test
	$(BUILD)/tests/platform_acpi_test

.PHONY: test-hda-probe
test-hda-probe:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/hda_probe_test.cpp -o $(BUILD)/tests/hda_probe_test
	$(BUILD)/tests/hda_probe_test

.PHONY: test-ethernet-dma
test-ethernet-dma:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/ethernet_dma_test.cpp -o $(BUILD)/tests/ethernet_dma_test
	$(BUILD)/tests/ethernet_dma_test

.PHONY: test-pci-caps
test-pci-caps:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/pci_caps_test.cpp -o $(BUILD)/tests/pci_caps_test
	$(BUILD)/tests/pci_caps_test

.PHONY: test-pci-config-smp
test-pci-config-smp:
	CXX="$(CXX)" bash tests/pci_config_smp_test.sh

.PHONY: test-exfat-entry
test-exfat-entry:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/exfat_entry_test.cpp -o $(BUILD)/tests/exfat_entry_test
	$(BUILD)/tests/exfat_entry_test

.PHONY: test-exfat-stream
test-exfat-stream:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/exfat_stream_test.cpp -o $(BUILD)/tests/exfat_stream_test
	$(BUILD)/tests/exfat_stream_test

.PHONY: test-network-pci
test-network-pci:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/network_pci_test.cpp -o $(BUILD)/tests/network_pci_test
	$(BUILD)/tests/network_pci_test

.PHONY: test-acpi-shutdown
test-acpi-shutdown:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/acpi_shutdown_test.cpp -o $(BUILD)/tests/acpi_shutdown_test
	$(BUILD)/tests/acpi_shutdown_test

.PHONY: test-i2c-hid
test-i2c-hid:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/i2c_hid_test.cpp -o $(BUILD)/tests/i2c_hid_test
	$(BUILD)/tests/i2c_hid_test

.PHONY: test-dw-i2c
test-dw-i2c:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/dw_i2c_test.cpp -o $(BUILD)/tests/dw_i2c_test
	$(BUILD)/tests/dw_i2c_test

.PHONY: test-security-defs
test-security-defs:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra tests/security_defs_test.cpp kernel/lib/ed25519.cpp -o $(BUILD)/tests/security_defs_test
	$(BUILD)/tests/security_defs_test

.PHONY: test-activation-claim
test-activation-claim:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Werror tests/activation_claim_test.cpp -o $(BUILD)/tests/activation_claim_test
	$(BUILD)/tests/activation_claim_test

.PHONY: test-product-code
test-product-code:
	@mkdir -p $(BUILD)/tests
	$(CXX) -std=c++20 -O2 -Wall -Wextra tests/product_code_test.cpp -o $(BUILD)/tests/product_code_test
	$(BUILD)/tests/product_code_test
