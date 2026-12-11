# EnoaOS executable compatibility roadmap

This is an engineering plan, not a claim of binary compatibility. Current user-mode applications are native x86-64 static ELF ET_EXEC binaries, with EnoaOS syscalls. The existing x86-64 UEFI boot and kernel remain unchanged.

## Stage 1 — native ELF32

The kernel's `kernel/proc/elf.cpp` currently recognizes ELFCLASS64 and EM_X86_64. `kernel/arch/x86_64/gdt.cpp` has a 64-bit user-code descriptor, and `kernel/proc/syscall.cpp` configures the 64-bit syscall entry. The current user stack address is above 4 GiB. Consequently, changing the ELF class test alone cannot execute an ELF32 program safely.

1. **Implemented; new CI pending:** extract a bounded executable format/segment validator with independent ELF64 and ELF32 fixtures: class, endian, machine, executable type, header table range, segment bounds, entry point and integer overflow checks. The shared validator is used by the native loader and local installer. ELF32 images can be validated but cannot yet run; the loader explicitly refuses them before mapping. Native ELF64 regressions must pass before moving to compatibility mode.
2. **Experimental execution path implemented, CI pending:** ABI metadata, per-CPU GDT 32-bit user-code descriptor, IRETQ entry/return and low-address user stack. The loader selects Native32 only for explicit administrator `run32` foreground launches. Normal run/spawn and the app installer still reject ELF32. This is a draft diagnostic path, not production compatibility.
3. **Minimal native ABI implemented, CI pending:** INT 0x80 uses EAX=number, EBX/ECX/EDX=arguments, EAX=result. Only EXIT, console WRITE (fd 1/2), GETPID, YIELD, SLEEP_MS and BRK are allowed initially. Invalid calls return E_NOSYS, pointers are checked below 3 GiB and against user page permissions. Native64 syscall dispatch rejects Native32 processes; AMD/Hygon compatibility SYSCALL has a reject entry, SYSENTER is disabled. No Linux i386 ABI or TLS support.
4. **Freestanding NASM fixture added:** `run32 hello32` checks low-address stack, heap query, syscalls and error returns; fault and unsupported syscall modes test isolation. CI runs these and a native ELF64 program on a disposable disk. Next: a native i386 CRT, C syscall wrappers, file operations and broader mixed-ABI/SMP tests. Add negative tests (wrong machine, truncated ELF, invalid pointers, bad segments) and mixed ELF32/ELF64 scheduler regressions.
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

## Experimental i386 milestone validation

The diagnostic is available in draft media via `run32 hello32` (administrator only). It should print `ELF32: Hello from native i386 ring 3!` and return 32. The normal `hello32` invocation must refuse; `run32 hello` must refuse the wrong architecture. `run32 hello32 fault` and `run32 hello32 syscall` exercise error isolation; the subsequent native64 application must still work. QEMU test: `scripts/elf32-test.sh`. Results are pending; no verified runtime success is claimed. Native32 does not yet support general C applications, shared libraries, ordinary spawn/install, or Windows binaries. Keep this PR draft until execution and native regressions pass.

The preceding CI run exposed a TinyCC build/run regression after strict ELF validation and a test-keyboard quoting issue for paths with spaces. The pinned TinyCC configuration now uses its supported `CONFIG_TCC_SWITCHES` default `-static`, and user spawn failures report the loader's diagnostic. The QEMU keyboard mapping now emits quote keys. Both fixes require repeat integration testing. The audio scenario is allowed to run independently of a failed Studio test.

## Native i386 C SDK follow-up (experimental)

Base branch desktop/interaction-polish CI run 48763058525 verified the original assembly-only native i386 diagnostic, fault/legacy instruction isolation, repeat launch and native64 coexistence, and the repaired TinyCC/Studio/Jarvis scenario. This follow-up branch compat/i386-sdk adds freestanding C entry with a cdecl-compatible syscall wrapper and a small native header. The compiler target is i386-unknown-none-elf; binaries remain static ET_EXEC, not Linux programs. The raw argument string in EDI is delivered to main(const char* args), not standard argc/argv. Native32 still requires administrator run32. The ABI now additionally permits regular file OPEN, READ, WRITE and CLOSE (no socket descriptors) and GETCWD; existing VFS path policy, user page checks and low-address limits remain. The C fixture demo32 validates .bss initialization, heap grow/shrink, raw arguments, invalid pointers, invalid descriptors, file round-trip and refusal to write protected system paths. CI additionally checks the persisted Temp file and absence of protected-path creation after guest shutdown. General libc, malloc, threading, dynamic libraries, PE binaries, native32 installation and ordinary spawn remain out of scope. New integration test is pending. No change to main.

## Architecture-aware native application installation and PE inspection

CI run 48763837868 verified the native i386 C SDK fixture (arguments, heap, BSS, regular-file I/O, protected path refusal and ELF64 coexistence) before the follow-up changes. The local package installer now identifies ELF32/i386 and ELF64/x86-64 by validated headers and chooses /Program Files (x86) or /Program Files accordingly. Package IDs cannot collide across either architecture, legacy /apps or reserved system bundles. x86 package lookup is available only in the explicit administrator run32 path; normal execution still cannot launch ELF32. Existing native64 search and install remain available. No PE installation or execution is allowed.

The first PE32/PE32+ structure inspector validates bounded DOS, COFF, optional and section headers, non-overlapping raw/mapped section extents, executable entry and file-backed directory ranges. It implements a conservative subset of conventional Windows executable layouts, not a general PE verifier, trust/signature checker, DLL loader or Win32 runtime. exeinfo PATH reads at most 16 MiB and reports architecture, image base, entry RVA and section/subsystem metadata without mapping or executing the image. Local Clang ASan/UBSan inspection of independently linked i686 and x86-64 PE fixtures passed, including every truncated prefix of those files; the tested header's git blob matched the committed source. New host malformed-image tests and a QEMU integration scenario cover architecture routing, persisted x86 package bytes, launch by name and quoted path, duplicate refusal and real PE inspection with installation refusal. These new guest tests remain pending. Next PE step: isolated section mapping and relocation/import validation, then a documented minimal console runtime. No Windows application execution claim.
