# EnoaOS executable compatibility roadmap

This is an engineering plan, not a claim of binary compatibility. Current user-mode applications are native x86-64 static ELF ET_EXEC binaries, with EnoaOS syscalls. The existing x86-64 UEFI boot and kernel remain unchanged.

## Stage 1 — native ELF32

The kernel's `kernel/proc/elf.cpp` currently recognizes ELFCLASS64 and EM_X86_64. `kernel/arch/x86_64/gdt.cpp` has a 64-bit user-code descriptor, and `kernel/proc/syscall.cpp` configures the 64-bit syscall entry. The current user stack address is above 4 GiB. Consequently, changing the ELF class test alone cannot execute an ELF32 program safely.

1. **Implemented; new CI pending:** extract a bounded executable format/segment validator with independent ELF64 and ELF32 fixtures: class, endian, machine, executable type, header table range, segment bounds, entry point and integer overflow checks. The shared validator is used by the native loader and local installer. ELF32 images can be validated but cannot yet run; the loader explicitly refuses them before mapping. Native ELF64 regressions must pass before moving to compatibility mode.
2. **Foundation implemented; execution still disabled:** process ABI metadata, per-CPU GDT ring-3 32-bit code descriptor and ABI-specific stack address limits (i386 stack top 0xBFFFF000) are present. Native64 remains the only assigned ABI. Next: compatibility-mode entry/return, validated address space limits, safe handling of legacy syscall instructions, context switches, faults and process exit. Do not select the 32-bit descriptor before its syscall entry and QEMU execution tests are ready.
3. Introduce a dedicated 32-bit syscall entry and argument marshalling. Validate zero-extended user pointers and lengths against the 32-bit process range. Do not blindly reuse native 64-bit struct layouts.
4. Build a minimal native i386 CRT and syscall library; execute a tiny freestanding ELF32 hello/exit, then read/write/open and memory allocation. Add negative tests (wrong machine, truncated ELF, invalid pointers, bad segments) and mixed ELF32/ELF64 scheduler regressions.
5. Route verified native i386 packages into `/Program Files (x86)` only when execution tests pass; keep native x86-64 packages under `/Program Files`.

Native ELF32 support is not the same as supporting arbitrary Linux i386 applications. Linux binaries need a compatible syscall ABI and possibly a dynamic loader and libraries.

## Stage 2 — Windows application compatibility

Start with a small independently implemented compatibility subsystem, not a promise that all Windows programs work.

1. PE32+ and PE32 validation: DOS/PE signatures, COFF machine, optional header, image bounds, sections, entry point, import/relocation tables, integer overflow and permission validation.
2. Map PE sections at a supported image base, handle relocations and imports, and implement the chosen Windows calling convention, process environment and exception behavior.
3. Provide a limited native Win32 API shim for console output, process exit, memory allocation, file operations and error reporting. Implement only documented semantics; do not redistribute proprietary Windows DLLs.
4. First target an independently compiled trivial Windows console program that imports a minimal documented API subset. Add tests for malformed executables, unresolved imports, permissions and native regression.
5. Expand runtime imports and threading; then window/message APIs, graphics, registry/configuration and networking as separate milestones. Complex installers, drivers, games, DirectX and DRM are separate long-term compatibility problems.

Keep all loader paths unprivileged by default, avoid automatic execution on installation, and retain the existing EnoaOS executable ABI. Do not accept PE/ELF32 in the installer until corresponding runtime validation is working.

## Release gate

Before adding these loaders, verify Studio/Jarvis, native package installation and existing ELF64 CI. Each compatibility stage must pass standalone validation and QEMU execution tests on disposable disk images. No changes to the bootloader's kernel ELF64 contract.
