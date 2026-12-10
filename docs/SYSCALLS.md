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
| 2 | `READ_CHAR` | `flags` (1 = do not block) | next byte of keyboard input (UTF-8; arrows and editing keys as VT100 sequences), `E_AGAIN` if none and not blocking, `-1` if the process is being killed |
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
| 20 | `NET_INFO` | `NetInfo* out` | 0; link state, IPv4 address, mask, gateway, DNS, MAC, NIC model |
| 21 | `NET_RESOLVE` | `const char* host, uint8 ip[4]` | 0; dotted address, `/etc/hosts`, then DNS |
| 22 | `NET_PING` | `const uint8 ip[4], uint16 seq, uint32 timeout_ms` | round trip in microseconds |
| 23 | `NET_CONNECT` | `const char* host, uint16 port, uint32 flags, uint32 timeout_ms` | socket fd 32–39 |
| 24 | `TTY_SIZE` | – | `columns << 16 \| rows` of the terminal |
| 25 | `BRK` | `uint64 new_end` (0 = query) | end of the heap after the call; unchanged if refused |
| 29 | `PROJECT_DOMAIN` | `const char* name, flags` (0 add, 1 remove) | 0; `E_INVAL` bad name, `E_ACCES` reserved name, `E_NOSPC` 64 domains listed |
| 30 | `GETCWD` | `char* buf, size` | length of the working folder; `E_INVAL` buffer too small |
| 31 | `CHDIR` | `const char* path` | 0; `E_NOENT` missing, `E_INVAL` not a folder or too long |
| 26 | `SEEK` | `fd, int64 offset, whence` | new position; `SEEK_SET 0`, `SEEK_CUR 1`, `SEEK_END 2`, only within the file |

Open flags: `O_READ 1`, `O_WRITE 2`, `O_CREATE 4`, `O_TRUNC 8`, `O_APPEND 16`.

`E_AGAIN` is -11. `E_ACCES` (-13) means the change would touch protected
system data (`/EFI`, `/EnoaOS`, `/bin`, `/lib`, `/apps`, `/system`, `/etc`,
see docs/ARCHITECTURE.md); programs keep their files in the home folder.

## Terminal

The console understands ANSI/VT100 escape sequences: cursor movement and
positioning (`CSI A B C D G d H f`), erasing (`CSI J K`), save/restore
(`CSI s u`, `ESC 7 8`), showing/hiding the cursor (`CSI ?25 h/l`) and colours
(`SGR` 0, 1, 7, 22, 27, 30–37, 39, 40–47, 49, 90–97, 100–107, 256 colours
`38;5;n` and true colour `38;2;r;g;b`). Attributes are reset when a program
exits. Keys arrive as VT100 sequences: arrows `ESC [ A/B/C/D`, Home `ESC [ H`,
End `ESC [ F`, Insert/Delete `ESC [ 2~ / 3~`, PgUp/PgDn `ESC [ 5~ / 6~`;
Ctrl+letter is the control byte (Ctrl+S = 19). `user/edit.cpp` is a complete
full-screen example.

## Memory

The heap starts right after the program image and grows with `BRK` (zeroed
pages, at most 1 GiB). `libenoa` has `malloc`/`free`/`calloc`/`realloc` and
`new`/`delete` on top of it.

Programs are found in `/bin`, then in installed bundles (`/apps/<bundle>/`).

Relative paths are resolved against the process working directory, which is
inherited from the parent (the shell passes its current directory).

## Network

`NET_CONNECT` opens a TCP connection; with the flag `NET_TLS` (1) it is TLS 1.2
with certificate validation against `/system/ssl/ca-bundle.pem` and
`/etc/ssl/extra-ca.pem`, so a program never sees an unverified server. The
returned fd works with `WRITE`, `READ` (0 = the server closed the connection)
and `CLOSE`; a process holds up to 8 connections and they are closed when it
exits. Reads give up after 30 s without data and return `E_INTR` on Ctrl+C.

| Error | Value | Meaning |
|---|---|---|
| `E_NETDOWN` | -100 | no link or no DHCP lease |
| `E_CONNRESET` | -104 | the connection broke |
| `E_TIMEDOUT` | -110 | no answer in time (also: no ping reply) |
| `E_CONNREFUSED` | -111 | nothing listens on that port |
| `E_NOHOST` | -200 | the name could not be resolved |
| `E_TLS` | -201 | handshake or certificate check failed |

`enoa::error_text(err)` gives a Czech description. A minimal HTTPS client:

```cpp
int fd = enoa::connect("enoasoft.cz", 443, sys::NET_TLS);
if (fd < 0) { enoa::printf("%s\n", enoa::error_text(fd)); return 1; }
const char req[] = "GET / HTTP/1.0\r\nHost: enoasoft.cz\r\n\r\n";
enoa::write_all(fd, req, sizeof(req) - 1);
char buf[4096]; long n;
while ((n = enoa::read(fd, buf, sizeof(buf))) > 0) enoa::write(1, buf, n);
enoa::close(fd);
```

`user/ping.cpp` and `user/fetch.cpp` are complete examples.

```cpp
struct NetInfo {
    uint32_t up;
    uint8_t  ip[4], mask[4], gateway[4], dns[4];
    uint8_t  mac[6], _pad[2];
    char     nic[32];
};
```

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
- The stack is 1 MiB below `0x00007FFFFFFFF000`.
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
3. `make run`, then in the shell: `myprog some arguments`.

## C programs

`user/libc` is a small C library for portable C code: `stdio.h` (buffered
`FILE`, `printf` family including `%a`/`%g`, `fopen`/`fseek`/`tmpfile`,
stdin with line editing and history), `stdlib.h`, `string.h`, `ctype.h`,
`math.h` (x87 extended precision), `setjmp.h`, `time.h` (UTC), `errno.h`,
`locale.h` ("C") and `signal.h` (accepted, never delivered). C sources are
compiled with `$(USER_CFLAGS)` and `-Dmain=__enoa_c_main`, then linked with
`$(LIBC_OBJ) $(BUILD)/user/libc/cstart.o $(USER_LIB_OBJ)`; `main(argc, argv)`
gets the arguments split at spaces (double quotes group them). Lua 5.4
(`/bin/lua`) and TinyCC (`/bin/tcc`) are built this way.

A small POSIX layer covers what ported tools expect: `fcntl.h` (`open`),
`unistd.h` (`read`, `write`, `close`, `lseek`, `unlink`, `access`,
`getcwd`, `chdir`, `isatty`, `sleep`), `sys/stat.h`, `sys/time.h`,
`inttypes.h`, `realpath`, `setenv`/`environ`, `fdopen`/`fileno`. `execv`
runs the program, waits and exits with its code (there is no process
replacement yet); `mmap` returns `ENOSYS`.

### Compiling C on EnoaOS

`tcc` (TinyCC 0.9.28, LGPL-2.1) compiles C on the system itself into static
EnoaOS programs. Its headers, `crt1.o`, `libc.a` (this C library) and
`libtcc1.a` are installed in `/lib/tcc`:

```text
> tcc -o hello hello.c util.c       # compile and link
> ./hello svet                      # run by path
> tcc -c util.c                     # object file only
```

In Enoa Studio, Ctrl+R on a `.c` file compiles it next to the source and runs
it. Not supported yet: `tcc -run` (needs executable memory from `mmap`),
shared libraries, `-g` debugging. `make test-tcc` checks it in QEMU.
