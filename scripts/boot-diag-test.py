#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Start-up diagnostics on the serial console: EnoaBoot's phases 1..8 in
order, then the kernel's acknowledgement with the same number of memory
regions the loader handed over, for several memory sizes; a damaged kernel
leaves phase 3 as the last line before the error.
usage: scripts/boot-diag-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]
fails = 0
def check(name, ok, log=""):
    global fails
    print(("  OK    " if ok else "  FAIL  ") + name)
    if not ok:
        fails += 1; print(log[-1500:])

def boot(img, mem, w):
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(w / "g"), "--disk", str(img), "--nic", "none", "--mem", mem,
                    "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "9", "--end-wait", "1"],
                   check=True, timeout=120, capture_output=True)
    return (w / "g.serial.txt").read_text(errors="replace").replace("\r", "")

with tempfile.TemporaryDirectory() as d:
    w = Path(d)
    for mem in ("512", "3072"):
        log = boot(DISK, mem, w)
        phases = [int(x) for x in re.findall(r"\[EnoaBoot (\d)/8\]", log)]
        check(f"{mem} MiB: loader phases 1..8 in order", phases == list(range(1, 9)), log)
        handed = re.search(r"\[EnoaBoot 8/8\].*mapa (\d+) oblasti \(popisovacu (\d+)\)", log)
        got = re.search(r"\[EnoaOS\] prevzato od zavadece: mapa (\d+) oblasti, (\d+) MiB volne", log)
        check(f"{mem} MiB: kernel acknowledges the same map ({handed.group(1) if handed else '?'} regions)",
              bool(handed and got and handed.group(1) == got.group(1) and int(got.group(2)) > int(mem) // 2), log)
    img = w / "bad.img"; shutil.copyfile(DISK, img)
    (w / "k").write_bytes(b"\x7fELF" + b"\0" * 20)
    subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(w / "k"), "::/EnoaOS/kernel.elf"], check=True)
    log = boot(img, "512", w)
    last = re.findall(r"\[EnoaBoot (\d)/8\]", log)
    check("damaged kernel: last phase is 3 and the error follows, no acknowledgement",
          last and last[-1] == "3" and "neplatny kernel" in log and "prevzato" not in log, log)
sys.exit(1 if fails else print("PASS: start-up diagnostics"))
