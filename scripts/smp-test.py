#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Several CPU cores: all of them start, user programs run in parallel with
correct results, FPU state stays per thread, and the kernel (files, process
creation, crashes) keeps working while other cores compute.
usage: scripts/smp-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
img = work / "disk.img"; shutil.copyfile(DISK, img)
script = ("ci\nheslo1\nheslo1\nsmp-pc\n\n{w:3}ci\nheslo1\n{w:4}"
          "cpu\n{w:1}"
          "par 4\n{w:25}"
          "run fputest\n{w:6}"
          "bg par 3\n{w:1}"                                   # computing on other cores while the kernel works
          "echo jadra > /Users/ci/a.txt\n{w:1}cat /Users/ci/a.txt\n{w:1}"
          "run spawner\n{w:12}"
          "par 2\n{w:15}"
          "par 4 sys\n{w:20}"
          "bg par 3\n{w:1}par 4 file\n{w:45}"                 # files from four cores while three compute
          "cpu\n{w:1}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "s"), "--disk", str(img), "--smp", "4",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", "3", "--", script],
               check=True, timeout=400)
log = (work / "s.serial.txt").read_text(errors="replace")
def expect(cond, what):
    if not cond: print(f"  FAIL  {what}\n---- serial ----\n{log}"); sys.exit(1)
    print(f"  ok    {what}")
expect("SMP: 4 z 4 jader bezi" in log, "all four CPUs started (INIT-SIPI, trampoline, long mode)")
expect(log.count("  CPU 3  APIC") >= 1, "cpu lists every core")
runs = re.findall(r"par(?: sys)?: 1 uloha (\d+) ms, (\d+) uloh najednou (\d+) ms, zrychleni (\d+)\.(\d+)x, vysledky (\w+)", log)
expect(len(runs) >= 3 and all(r[5] == "sedi" for r in runs), "parallel results are correct")
expect("par sys:" in log and "par sys:" in log and "vysledky sedi" in log.split("par sys:")[1].split("\n")[0],
       "programs making many system calls (outside the big lock) run correctly in parallel")
speed = max(int(r[3]) + int(r[4]) / 100 for r in runs)
cores = os.cpu_count() or 1
if cores >= 2: expect(speed >= 1.4, f"real speed-up on {cores} host cores ({speed:.2f}x)")
else: print(f"  skip  speed-up (host has 1 core, measured {speed:.2f}x)")
expect("vsechny vysledky sedi, FPU stav je izolovany" in log, "FPU/SSE state isolated between threads on different cores")
expect("ci@smp-pc /Users/ci > cat /Users/ci/a.txt\njadra" in log, "files work while other cores compute")
expect("crash skoncil s kodem" in log and "ja zijem dal" in log, "a crashing process on one core does not take the system down")
expect("par file: 4 procesu, 1536 KiB zapsano a overeno" in log and "chyb 0" in log,
       "four processes write, read back and delete files at once (VFS outside the big lock)")
expect("PANIC" not in log and "panic" not in log.lower().replace("panic_", ""), "no kernel panic")
shutil.rmtree(work, ignore_errors=True)
print("smp test passed")
