# Security policy

## Supported versions

EnoaOS is pre-alpha. Only the latest commit on `main` receives fixes.

| Version | Supported |
|---|---|
| `main` (0.6.x) | ✓ |
| older tags | – |

## Reporting a vulnerability

**Do not open a public issue for security problems.**

Report privately through GitHub:
**Security** tab → **Report a vulnerability**
(https://github.com/Paulie057/EnoaOS/security/advisories/new).

Please include:

- the affected component (bootloader, kernel subsystem, syscall, driver, file system),
- the commit or version,
- step-by-step reproduction (QEMU command line, program or disk image if needed),
- impact as you understand it (for example: ring-3 process reads kernel memory).

We aim to acknowledge reports within **7 days** and to agree on a disclosure
date with you. Please give us reasonable time to fix the issue before you
disclose it publicly.

## Scope

In scope: privilege escalation from ring 3, kernel memory disclosure,
syscall argument validation bugs, isolation between processes, file system
corruption from crafted images, weaknesses in account password storage and
in license and update verification (forged or modified keys or `.enu`
packages accepted by an official build, path traversal in update packages),
TLS certificate validation, activation token forgery and the activation
server (`server/activation`).

Out of scope: denial of service by a local administrator, physical attacks,
and findings that require modifying the kernel image.

## Current security model (0.6)

Known limitations, so you do not have to report them:

- single CPU, no SMAP/SMEP yet,
- all processes run as the logged-in user; there are no file permissions on FAT32,
- `/etc/passwd` stores salted SHA-256 hashes stretched 10 000×; a memory-hard
  function (Argon2) is planned,
- the disk image is not encrypted and Secure Boot is not supported,
- license checks run in a kernel whose source is public; rebuilding without
  them is a license violation, not a vulnerability. Builds from source use the
  public development key on purpose (`DEV KEY`).
