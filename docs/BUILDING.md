# Building and running EnoaOS

## Toolchain

| Tool | Used for | Package (Debian/Ubuntu) |
|---|---|---|
| clang ≥ 16 | C++20 compiler for all targets | `clang` |
| lld | `lld-link` (PE32+ bootloader), `ld.lld` (ELF kernel and programs) | `lld` |
| nasm | assembly | `nasm` |
| sbsign | signs BOOTX64.EFI for Secure Boot (unsigned without it) | `sbsigntool` |
| virt-fw-vars | enrolls test keys in OVMF for `make test-secure-boot` | `pip install virt-firmware` |
| git | fetches pinned lwIP, BearSSL and Lua sources at build time | `git` |
| llvm-strip or strip | removes debug info from the installed kernel and programs | `llvm` or `binutils` |
| Python 3 + Pillow | font generator | `python3-pil` |
| DejaVu Sans Mono | console font source | `fonts-dejavu-core` |
| mtools, dosfstools, gdisk | disk image | `mtools dosfstools gdisk` |
| xorriso | installer ISO | `xorriso` |
| qemu-img | target disk for `run-iso`, `make vdi` | `qemu-utils` |
| Python `cryptography` | license/update tools, tests | `python3-cryptography` |
| QEMU + OVMF | running and testing | `qemu-system-x86 ovmf` |

No cross-compiler build is needed: clang targets `x86_64-unknown-windows`
for the UEFI bootloader and `x86_64-unknown-none-elf` for the kernel and
programs.

## Make targets

| Target | Description |
|---|---|
| `make` | build `build/enoaos.img` |
| `make run` | boot the image in QEMU (q35, 256 MiB, OVMF), serial log on stdout |
| `make debug` | like `run`, but QEMU waits for GDB on port 1234 |
| `make iso` | installer/live ISO `build/enoaos-$(VERSION).iso` |
| `make run-iso` | boot the ISO with an empty 2 GiB SATA disk (like VirtualBox) |
| `make vdi` | VirtualBox disk with EnoaOS preinstalled |
| `make update` | signed update package `build/enoaos-$(VERSION).enu` (`UPDATE_KEY=…`) |
| `make test-install` | ISO install, first boot, update and rollback, headless |
| `make test` | headless smoke test: boots and checks the serial log |
| `make test-crypto` | SHA-512/Ed25519 against RFC 8032 and pyca/cryptography |
| `make test-license` | issue/verify round trip with the development key |
| `make test-desktop` | host-side framebuffer tests for the desktop and terminal |
| `make test-keymap` | Czech/US PS/2 mappings, dead keys, modifiers and UTF-8 |
| `make clean` | remove `build/` (also resets accounts and files on the disk image) |
| `make help` | list targets and variables |

Variables you can override:

```sh
make run OVMF_CODE=/path/OVMF_CODE.fd OVMF_VARS=/path/OVMF_VARS.fd
make run QEMUFLAGS="-machine q35 -m 1G -serial stdio -no-reboot -enable-kvm"
make FONT_TTF=/usr/share/fonts/TTF/DejaVuSansMono.ttf   # Arch Linux path
make LICENSE_PUBKEY=~/enoasoft-keys/prod/public.key     # official release builds
```

The tests and the license tool need the Python package `cryptography`
(`pip install cryptography` or `apt install python3-cryptography`).

## Build outputs

```text
build/BOOTX64.EFI      EnoaBoot
build/kernel.elf       kernel with debug symbols
build/user/*.elf       user programs
build/esp.img          FAT32 EFI System Partition
build/enoaos.img       64 MiB GPT disk with the ESP at 1 MiB
build/stage/           the system tree shared by the disk image, ISO and updates
build/live.img         RAM disk of the live system (FAT32)
build/efiboot.img      El Torito EFI image: bootloader, kernel, live.img as initrd
build/enoaos-X.Y.Z.iso installer / live ISO
build/enoaos-X.Y.Z.enu signed update package
```

The version comes from the `VERSION` file.

## Debugging

```sh
make debug &
gdb build/kernel.elf -ex 'target remote :1234' -ex 'break kmain' -ex 'continue'
```

- `kprintf` output also goes to COM1, so the terminal running `make run`
  shows the whole log even when the screen is busy.
- A kernel fault prints registers, CR2 and a frame-pointer backtrace. Map
  addresses to source with `llvm-addr2line -e build/kernel.elf <address>`.
- A fault in a user program only kills that program; the shell shows the
  exception, RIP and faulting address.

## Inspecting the disk image

```sh
mdir  -i build/enoaos.img@@1M ::/home
mtype -i build/enoaos.img@@1M ::/etc/passwd
dd if=build/enoaos.img of=/tmp/esp.img bs=512 skip=2048 count=126976 && fsck.fat -n /tmp/esp.img
```

## Real hardware

```sh
sudo dd if=build/enoaos.img of=/dev/sdX bs=4M conv=fsync   # erases /dev/sdX
```

Requirements: UEFI firmware (CSM off), Secure Boot off, a GOP framebuffer,
an AHCI SATA controller for disk access, and a PS/2 keyboard or a firmware
with USB legacy keyboard emulation.
