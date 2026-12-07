#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""USB (xHCI) on a machine without a PS/2 controller, like most new PCs:
first-boot setup and login typed on a USB keyboard, USB mouse reports, and
unplugging / replugging the mouse.  usage: scripts/usb-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
img = work / "disk.img"; shutil.copyfile(DISK, img)
script = ("ci\nheslo1\nheslo1\nusb-pc\n\n{w:3}ci\nheslo1\n{w:4}"
          "echo Klavesnice_USB:/?\n{w:1}"
          "{m:40,20}{w:0.3}{m:-15,30}{w:0.3}{m:5,-5}{w:1}"
          "usb\n{w:1}"
          "{!device_del umouse}{w:2}usb\n{w:1}"
          "{!device_add usb-mouse,bus=xhci.0,id=umouse2}{w:3}usb\n{w:1}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "u"), "--disk", str(img), "--usb", "--no-ps2",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", "2", "--", script],
               check=True, timeout=300)
log = (work / "u.serial.txt").read_text(errors="replace")

def expect(cond, what):
    if not cond:
        print(f"  FAIL  {what}\n---- serial ----\n{log}"); sys.exit(1)
    print(f"  ok    {what}")
expect("PS/2 mys: nenalezena" in log, "machine has no PS/2 controller")
expect("[usb] xHCI" in log, "xHCI controller started (BIOS handoff, reset, rings)")
expect("ci@usb-pc /home/ci >" in log, "first-boot setup and login typed on the USB keyboard")
expect("Klavesnice_USB:/?" in log.split("echo Klavesnice_USB:/?", 1)[-1], "shifted characters over USB")
blocks = log.split("radic(u) xHCI,")[1:]          # one block per "usb" command
first = blocks[0] if blocks else ""
mouse_line = [l for l in first.splitlines() if " mys " in l]
expect(mouse_line and not mouse_line[0].rstrip().endswith(" 0 hlaseni"), "USB mouse reports arrive")
expect(len(blocks) >= 3 and blocks[1].lstrip().startswith("1 zarizeni"), "unplugged mouse is removed")
expect(blocks[2].lstrip().startswith("2 zarizeni") and " mys " in blocks[2], "replugged mouse is enumerated again (hot-plug)")
shutil.rmtree(work, ignore_errors=True)
print("usb test passed")
