# Contributing to EnoaOS

Thanks for your interest in EnoaOS. This document explains how to report
problems, propose changes and get a pull request merged.

> EnoaOS is **source-available**. By opening a pull request or submitting any
> other contribution you agree to the contribution terms in
> [section 4 of the LICENSE](LICENSE): EnoaSoft receives a perpetual,
> irrevocable license to use and relicense your contribution. Only contribute
> work that you wrote yourself or have the right to contribute.

## Ways to help

- **Report a bug**: open an issue with the *Bug report* template. Include the
  version or commit, how you ran it (QEMU command line or real hardware model)
  and the serial log (`make run` prints it to your terminal).
- **Suggest a feature**: use the *Feature request* template and describe the
  problem you want solved before the solution.
- **Security issues**: never in public issues. Follow [SECURITY.md](SECURITY.md).
- **Code and documentation**: pull requests are welcome. For anything larger
  than a small fix, open an issue first so we can agree on the approach.

## Development setup

See [docs/BUILDING.md](docs/BUILDING.md). In short:

```sh
make          # build the disk image
make run      # run it in QEMU
make test     # boot smoke test, must pass before you open a PR
make debug    # QEMU waits for GDB on :1234
```

## Pull request checklist

- [ ] The change has one clear purpose and the PR description explains why.
- [ ] `make` builds with **no warnings** (`-Wall -Wextra`).
- [ ] `make test` passes, and you tested the affected feature in QEMU by hand.
- [ ] New source files start with the copyright header (see below).
- [ ] User-visible changes are listed under *Unreleased* in `CHANGELOG.md`.
- [ ] ABI changes (`common/bootinfo.h`, `common/syscalls.h`) are documented in
      `docs/` and noted in the PR.

## Coding style

The kernel is freestanding C++20: no exceptions, no RTTI, no standard
library. Formatting follows `.clang-format` and `.editorconfig`.

- 4 spaces, no tabs (Makefiles and assembly excepted), lines up to ~120 columns.
- `snake_case` for functions and variables, `PascalCase` for types,
  `UPPER_CASE` for constants. Subsystems live in namespaces (`vmm::`, `sched::`, `vfs::`).
- Prefer fixed-width integer types (`uint64_t`) and explicit sizes for
  anything shared with hardware, the bootloader or userspace.
- Kernel code is compiled with `-mgeneral-regs-only`: no floating point in the kernel.
- Never block or sleep while holding an `IrqGuard`. Use `Mutex` for longer
  critical sections.
- Validate every pointer coming from userspace (`vmm::is_user_range`) before use.
- Comments explain *why*, not *what*. Reference the spec section for hardware code.

### File header

Every source file starts with:

```cpp
// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
```

(`;` instead of `//` in NASM files, `#` in Python and shell scripts.)

## Commit messages

```text
area: short summary in the imperative mood

Longer explanation of what changed and why, wrapped at 72 columns.
```

Examples of areas: `boot`, `mm`, `sched`, `proc`, `fs`, `drivers`, `shell`,
`user`, `build`, `docs`, `ci`.

## Branches and releases

- `main` is always buildable and passes CI.
- Work happens in feature branches and is merged by pull request.
- Releases are tagged `vMAJOR.MINOR.PATCH`; the changelog follows
  [Keep a Changelog](https://keepachangelog.com/) and versions follow
  [Semantic Versioning](https://semver.org/) (pre-1.0: minor versions may break ABI).

## Gemini UI design reviews

For any EnoaOS screen, capture the running UI as PNG and describe the design
decision you want reviewed. The tool sends that image and the brief to Google
and returns a Czech Markdown review. Only select screenshots suitable for sharing.

For local use, set `GEMINI_API_KEY` in your environment and run:

```sh
python3 tools/design-review.py docs/images/enoa-studio-0.8.png "Jak rozšířit náhled na displeji 1280 × 800?"
```

For GitHub Actions, add the repository Actions secret `GEMINI_API_KEY`.
Run **Gemini design review** manually, select a PNG filename from
`docs/images`, enter the brief, then download the `gemini-design-review`
artifact. To select a different image-capable model, set `GEMINI_MODEL` as
a local environment variable or an Actions repository variable. Review the
proposal, implement it and repeat with a fresh screenshot to check the result.
