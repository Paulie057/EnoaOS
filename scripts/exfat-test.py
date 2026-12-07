#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""exFAT on a USB stick, end to end.

The image is made by mkfs.exfat and filled by tools/exfat-image.py (an
independent implementation): a contiguous (NoFatChain) file, a fragmented
FAT-chain file, a directory with a Unicode name and a nearly full root
directory. EnoaOS then reads, writes, appends (turning the contiguous file
into a FAT chain), copies, creates directories, grows the root directory and
deletes. Afterwards fsck.exfat and the Python tool check the result.
usage: scripts/exfat-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import os, shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
tool = [sys.executable, "tools/exfat-image.py"]
img = work / "stick.img"
subprocess.run(tool + ["create", str(img), "64"], check=True)
def put(path, data, fat=False):
    f = work / "tmp.bin"; f.write_bytes(data)
    subprocess.run(tool + ["put", str(img), path, str(f)] + (["--fat"] if fat else []), check=True)
put("hello.txt", b"Ahoj z exFAT\n")
big = bytes((i * 13 + 7) % 251 for i in range(300 * 1024))
put("big.bin", big, fat=True)
subprocess.run(tool + ["mkdir", str(img), "Fotky"], check=True)
put("Fotky/Žluťoučký kůň.txt", "příliš\n".encode())
for i in range(38): put(f"f{i:02d}.txt", f"soubor {i}\n".encode())      # root nearly full: creating more must grow it

def fsck(label):
    part = work / "part.img"
    with open(img, "rb") as f, open(part, "wb") as p: f.seek(1 << 20); p.write(f.read())
    r = subprocess.run(["fsck.exfat", "-n", str(part)], capture_output=True, text=True)
    if r.returncode != 0: print(f"  FAIL  fsck.exfat ({label})\n{r.stdout}{r.stderr}"); sys.exit(1)
    print(f"  ok    fsck.exfat clean ({label})")
fsck("fixture")

disk = work / "disk.img"; shutil.copyfile(DISK, disk)
M = "/media/usb0p1"
script = ("ci\nheslo1\nheslo1\nexfat-pc\n\n{w:3}ci\nheslo1\n{w:5}"
          f"cat {M}/hello.txt\n{{w:1}}ls {M}/Fotky\n{{w:1}}"
          f"echo pridano >> {M}/hello.txt\n{{w:1}}"
          f"cp {M}/big.bin {M}/kopie.bin\n{{w:4}}"
          f"mkdir {M}/Novy\n{{w:1}}echo vnoreny > {M}/Novy/a.txt\n{{w:1}}"
          f"echo prvni > {M}/rust1.txt\n{{w:1}}echo druhy > {M}/rust2.txt\n{{w:1}}echo treti > {M}/rust3.txt\n{{w:1}}"
          f"rm {M}/f05.txt\n{{w:1}}rm {M}/Fotky\n{{w:1}}"
          f"cat {M}/rust3.txt\n{{w:1}}ls /media\n{{w:1}}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "e"), "--disk", str(disk), "--usb",
                "--qdrive", f"if=none,id=st,format=raw,file={img}", "--device", "usb-storage,bus=xhci.0,drive=st",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "16", "--end-wait", "3", "--", script],
               check=True, timeout=300)
log = (work / "e.serial.txt").read_text(errors="replace")

def expect(cond, what):
    if not cond: print(f"  FAIL  {what}\n---- serial ----\n{log}"); sys.exit(1)
    print(f"  ok    {what}")
def cat(path):
    r = subprocess.run(tool + ["cat", str(img), path], capture_output=True)
    return r.stdout if r.returncode == 0 else None
expect("usb0p1 (exfat) pripojen do /media/usb0p1" in log, "exFAT partition mounted")
expect("Ahoj z exFAT" in log, "contiguous file read")
expect("Žluťoučký kůň.txt" in log, "Unicode name listed")
expect("treti" in log, "file in the grown root directory read back")
fsck("after EnoaOS")
r = subprocess.run(tool + ["check", str(img)], capture_output=True, text=True)
expect(r.returncode == 0, "set checksums and name hashes valid (independent tool)")
expect(cat("hello.txt") == b"Ahoj z exFAT\npridano\n", "append to a contiguous file (converted to a FAT chain)")
expect(cat("kopie.bin") == big, "300 KiB copy identical to the fragmented original")
expect(cat("Novy/a.txt") == b"vnoreny\n", "new directory and file inside it")
expect(cat("rust1.txt") == b"prvni\n" and cat("rust3.txt") == b"treti\n", "root directory grown by a cluster")
expect(cat("f05.txt") is None, "deleted file is gone")
expect(cat("Fotky/Žluťoučký kůň.txt") == "příliš\n".encode(), "non-empty directory was not deleted")
shutil.rmtree(work, ignore_errors=True)
print("exfat test passed")
