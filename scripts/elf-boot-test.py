#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""EnoaBoot refuses a damaged kernel before handing over control.
Boots throwaway copies of the disk image whose \\EnoaOS\\kernel.elf is
truncated, has its entry point in a data segment, or a segment pointing
past the end of the file; each must stop with a readable loader message on
the serial console and the kernel must never start. The untouched image
must boot. usage: scripts/elf-boot-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, struct, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]

def phdrs(k):
    phoff, = struct.unpack_from("<Q", k, 32); phnum, = struct.unpack_from("<H", k, 56)
    return [(phoff + i * 56, *struct.unpack_from("<IIQQQQQQ", k, phoff + i * 56)) for i in range(phnum)]

def entry_in_data(k):
    k = bytearray(k)
    for off, typ, flags, o, vaddr, pa, fsz, msz, al in phdrs(k):
        if typ == 1 and msz and not flags & 1:
            struct.pack_into("<Q", k, 24, vaddr); return bytes(k)
    raise SystemExit("no data segment")

def segment_past_end(k):
    k = bytearray(k)
    for off, typ, flags, o, vaddr, pa, fsz, msz, al in phdrs(k):
        if typ == 1 and msz and flags & 1:
            struct.pack_into("<QQ", k, off + 32, len(k) + 4096, len(k) + 8192); return bytes(k)
    raise SystemExit("no code segment")

CASES = [
    ("valid kernel boots", lambda k: k, None),
    ("truncated kernel", lambda k: k[:len(k) // 3], "segment saha za konec"),
    ("entry point in a data segment", entry_in_data, "vstupni bod neni ve spustitelnem segmentu"),
    ("segment past the end of the file", segment_past_end, "segment saha za konec"),
]

fails = 0
with tempfile.TemporaryDirectory() as d:
    w = Path(d)
    kernel = subprocess.run(["mtype", "-i", f"{DISK}@@1M", "::/EnoaOS/kernel.elf"], capture_output=True, check=True).stdout
    for name, damage, message in CASES:
        img = w / "disk.img"; shutil.copyfile(DISK, img)
        (w / "k").write_bytes(damage(kernel))
        subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(w / "k"), "::/EnoaOS/kernel.elf"], check=True)
        subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(w / "g"), "--disk", str(img), "--nic", "none",
                        "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "9", "--end-wait", "1"],
                       check=True, timeout=120, capture_output=True)
        log = (w / "g.serial.txt").read_text(errors="replace")
        kernel_started = "GDT + TSS" in log
        if message is None:
            ok = kernel_started and "CHYBA" not in log
        else:
            ok = ("neplatny kernel: " + message) in log and not kernel_started
        print(("  OK    " if ok else "  FAIL  ") + name)
        if not ok:
            fails += 1
            print(log[-1500:])
sys.exit(1 if fails else print("PASS: EnoaBoot validates the kernel before starting it"))
