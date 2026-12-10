#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""TinyCC on EnoaOS: compile a two-file C program with `tcc` inside the guest
and run the result (argv, printf with floats, malloc, qsort, file I/O); a
compile error is reported; Enoa Studio's Ctrl+R compiles and runs a .c file.
usage: scripts/tcc-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

MAIN = r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int soucet(const int* a, int n);
static int cmp(const void* x, const void* y) { return *(const int*)x - *(const int*)y; }
int main(int argc, char** argv) {
    int a[] = {5, 3, 9, 1, 7};
    qsort(a, 5, sizeof a[0], cmp);
    char* s = malloc(64);
    snprintf(s, 64, "serazeno %d %d %d %d %d", a[0], a[1], a[2], a[3], a[4]);
    printf("tcc-ok %s soucet=%d pi=%.3f argc=%d arg1=%s\n", s, soucet(a, 5), 3.14159, argc, argc > 1 ? argv[1] : "-");
    FILE* f = fopen("/src/out.txt", "w");
    fprintf(f, "zapsano z C %zu\n", strlen(s));
    fclose(f);
    free(s);
    return 7;
}
'''
UTIL = r'''int soucet(const int* a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
'''
BAD = "int main(void) { return nedefinovano; }\n"
STUDIO = '#include <stdio.h>\nint main(void) { printf("studio-c-ok %d\\n", 6 * 7); return 0; }\n'


with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    disk = work / "disk.img"
    shutil.copyfile(sys.argv[1], disk)
    i = f"{disk}@@1M"
    subprocess.run(["mmd", "-i", i, "::/src"], check=True)
    for name, text in (("hello.c", MAIN), ("util.c", UTIL), ("bad.c", BAD), ("main.c", STUDIO)):
        (work / name).write_text(text)
        subprocess.run(["mcopy", "-o", "-i", i, str(work / name), "::/src/" + name], check=True)
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "cd /src\n{w:1}"
              "tcc -v\n{w:3}"
              "tcc -o hello hello.c util.c\n{w:15}"
              "./hello svet\n{w:4}"
              "tcc -c bad.c\n{w:6}"
              # Enoa Studio: Ctrl+R on a .c file compiles it with tcc and runs it
              "code /src\n{w:5}{!sendkey ctrl-r}{w:15}\n{w:2}{!sendkey ctrl-q}{w:2}")
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "guest"), "--disk", str(disk),
                    "--nic", "none", "--ovmf-code", sys.argv[2], "--ovmf-vars", sys.argv[3],
                    "--boot-wait", "18", "--end-wait", "2", "--", script], check=True, timeout=300)
    log = (work / "guest.serial.txt").read_text(errors="replace").replace("\r", "")
    out = subprocess.run(["mtype", "-i", i, "::/src/out.txt"], capture_output=True, text=True).stdout
    exe = subprocess.run(["mtype", "-i", i, "::/src/hello"], capture_output=True).stdout
    checks = [
        ("tcc -v reports the EnoaOS build", "0.9.28-enoaos" in log),
        ("hello compiled to an ELF executable", exe[:4] == b"\x7fELF" and "[tcc skoncil s kodem 0]" in log.split("./hello")[0]),
        ("program runs with argv, printf, qsort, malloc",
         "tcc-ok serazeno 1 3 5 7 9 soucet=25 pi=3.142 argc=2 arg1=svet" in log),
        ("exit code reaches the shell", "hello skoncil s kodem 7" in log),
        ("file written from C", "zapsano z C 18" in out),
        ("Studio Ctrl+R compiles and runs main.c", "tcc -o /src/main /src/main.c" in log and "studio-c-ok 42" in log),
        ("compile errors are reported", "nedefinovano" in log and "error" in log.split("tcc -c bad.c")[-1]),
    ]
    for name, ok in checks:
        print(("  OK    " if ok else "  FAIL  ") + name)
    if not all(ok for _, ok in checks):
        Path("/tmp/tcc-test.log").write_text(log)
        sys.exit(log[-4000:])
