# Third-party notices

EnoaOS is written from scratch. The following third-party material is used
during the build or is embedded, in modified form, in the binaries.

## DejaVu Sans Mono (console font)

`tools/mkfont.py` rasterizes **DejaVu Sans Mono** into the 8×16 bitmap font
compiled into the kernel (`build/gen/font8x16.inc`). The font itself is not
part of this repository; it is read from the build machine.

DejaVu fonts are based on Bitstream Vera fonts.

- Bitstream Vera: Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved.
  Bitstream Vera is a trademark of Bitstream, Inc.
- DejaVu changes are in the public domain.

The Bitstream Vera license permits copying, modifying and distributing the
font software, including derived glyphs, provided the copyright and
trademark notices are retained and the modified font is not sold by itself.
Full text: https://dejavu-fonts.github.io/License.html

## Algorithms and specifications

These are implemented from public specifications. The Ed25519 field and point
arithmetic follows the layout of TweetNaCl, which its authors placed in the
public domain:

| Area | Reference |
|---|---|
| UEFI boot services, GOP, file protocol | UEFI Specification 2.10 |
| ACPI tables (RSDP, XSDT, MADT, FADT), `_S5` lookup | ACPI Specification 6.5 |
| AHCI SATA controller | Serial ATA AHCI 1.3.1 |
| GPT partitions | UEFI Specification, chapter 5 |
| FAT32 and long file names | Microsoft FAT32 File System Specification (1.03) |
| SHA-256, SHA-512 | FIPS 180-4 |
| Ed25519 verification | RFC 8032; structure follows the public-domain TweetNaCl reference (D. J. Bernstein et al.) |
| Days-from-civil date conversion | Howard Hinnant, *chrono-Compatible Low-Level Date Algorithms* (public domain) |
| x86-64 paging, APIC, SYSCALL | Intel® 64 and IA-32 Architectures SDM; AMD64 APM |

## Test-only dependencies (not distributed)

`tests/` and `tools/enoa-license.py` use pyca/cryptography (Apache-2.0 OR BSD-3-Clause).

## Build tools (not distributed)

Clang/LLVM (Apache-2.0 WITH LLVM-exception), NASM (BSD-2-Clause),
mtools (GPL-3.0), dosfstools (GPL-3.0), gdisk (GPL-2.0), QEMU (GPL-2.0)
and OVMF/EDK II (BSD-2-Clause-Patent) are used only as tools and are not
part of EnoaOS.


## BearSSL

The kernel links BearSSL (TLS 1.2, X.509, crypto primitives), fetched on first
build from https://www.bearssl.org/git/BearSSL at a pinned commit.
Copyright (c) 2016 Thomas Pornin. MIT License. The license text ships in
`/system/bearssl-license.txt`.

## Mozilla CA root certificates

`/system/ssl/ca-bundle.pem` is copied from the build host's CA bundle, which
is derived from the Mozilla root store (Mozilla Public License 2.0,
https://www.mozilla.org/MPL/2.0/). It contains certificates only, unmodified.

## lwIP 2.2.1

The kernel links the lwIP IPv4 stack, fetched on first build from upstream
commit `77dcd25a72509eb83f72b033d219b1d40cd8eb95`. The source keeps its
original BSD notices. The image includes the upstream license in
`/system/lwip-license.txt`.

## Lua 5.4.7

`/bin/lua` is built from Lua 5.4.7 (https://www.lua.org), fetched at build
time from the official repository at a pinned commit. Copyright (C) 1994-2024
Lua.org, PUC-Rio. MIT license; the full text is installed as
`/system/lua-license.txt`.

## TinyCC 0.9.28

`/bin/tcc` and `/lib/tcc/lib/libtcc1.a` are built from Tiny C Compiler
(https://bellard.org/tcc/, https://repo.or.cz/tinycc.git), fetched at build
time from the GitHub mirror at commit
`79ba990875c3c316f8cd06672896063e38f40887` without modifications; EnoaOS
supplies only `user/tcc/config.h`. Copyright (C) 2001-2004 Fabrice Bellard
and contributors. GNU Lesser General Public License 2.1; the full text is
installed as `/system/tinycc-license.txt`. The corresponding source is the
pinned upstream commit plus that configuration file (`make build/user/tcc.elf`
rebuilds it). `/bin/tcc` is linked statically with EnoaOS's C library.
