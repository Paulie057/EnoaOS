# System call reference

The authoritative definitions are in [`common/syscalls.h`](../common/syscalls.h).

## Calling convention

| Register | Purpose |
|---|---|
| `rax` | syscall number in, result out |
| `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9` | arguments 1–6 |
| `rcx`, `r11` | clobbered by the CPU (`syscall` stores RIP/RFLAGS there) |

Negative results are errors (`E_NOENT = -2`, `E_IO = -5`, `E_BADF = -9`,
`E_FAULT = -14`, `E_EXIST = -17`, `E_INVAL = -22`, `E_MFILE = -24`,
`E_NOSPC = -28`, `E_ROFS = -30`, `E_NOSYS = -38`, `E_NOTEMPTY = -39`).
Every pointer argument is checked against the process page tables; an
invalid pointer returns `E_FAULT` instead of crashing the kernel.

## Calls

| # | Name | Arguments | Returns |
|---|---|---|---|
| 0 | `EXIT` | `int code` | does not return |
| 1 | `WRITE` | `fd, const void* buf, size_t len` | bytes written; fd 1 and 2 are the console |
| 2 | `READ_CHAR` | – | next key (blocking), `-1` if the process is being killed |
| 3 | `SLEEP_MS` | `uint64 ms` | 0 |
| 4 | `YIELD` | – | 0 |
| 5 | `GETPID` | – | process id |
| 6 | `UPTIME_MS` | – | milliseconds since boot |
| 7 | `FB_FILL` | `x, y, w, h, 0xRRGGBB` | 0; draws a rectangle on the framebuffer |
| 8 | `FB_INFO` | `uint32 out[2]` | 0; width and height |
| 9 | `SPAWN` | `const char* program, const char* args` | child pid; bare names are looked up in `/bin` |
| 10 | `WAIT` | `pid` | child's exit code |
| 11 | `OPEN` | `const char* path, uint32 flags` | fd ≥ 3 |
| 12 | `READ` | `fd, void* buf, size_t len` | bytes read, 0 at end of file |
| 13 | `CLOSE` | `fd` | 0 |
| 14 | `STAT` | `const char* path, DirEntry* out` | 0 |
| 15 | `READDIR` | `const char* path, uint64 index, DirEntry* out` | 1 = entry, 0 = end |
| 16 | `MKDIR` | `const char* path` | 0 |
| 17 | `UNLINK` | `const char* path` | 0; files and empty directories |
| 18 | `TIME` | – | Unix time (UTC) |
| 19 | `LICENSE_INFO` | `LicenseInfo* out` | 0; edition, licensee, seats, expiry, dev-key flag |

Open flags: `O_READ 1`, `O_WRITE 2`, `O_CREATE 4`, `O_TRUNC 8`, `O_APPEND 16`.

Programs are found in `/bin`, then in installed bundles (`/apps/<bundle>/`).

Relative paths are resolved against the process working directory, which is
inherited from the parent (the shell passes its current directory).

```cpp
struct DirEntry {
    char     name[96];
    uint64_t size;
    uint32_t is_dir;
    uint32_t _pad;
    uint64_t mtime;   // Unix time
};
```

## Process start

- Programs are static ELF64 executables (`ET_EXEC`) loaded at or above `0x10000`.
- The stack is 64 KiB below `0x00007FFFFFFFF000`.
- `rdi` holds a pointer to the argument string (one string, at most 200 bytes);
  `libenoa`'s `crt0` keeps it for `enoa::args()`.
- SSE is available; the FPU state is private to each thread.

## Writing a program

1. Create `user/myprog.cpp`:

   ```cpp
   // SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
   // Copyright (c) 2026 EnoaSoft. All rights reserved.
   #include "lib/enoa.h"
   using namespace enoa;

   int main() {
       printf("Hello from pid %d, args: '%s'\n", getpid(), args());
       return 0;
   }
   ```

2. Add `myprog` to `USER_PROGS` in the `Makefile`.
3. `make run`, then in the shell: `run myprog some arguments`.
