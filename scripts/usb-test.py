#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""USB (xHCI) on a machine without a PS/2 controller, like most new PCs.
1. root ports: first-boot setup and login typed on a USB keyboard, USB mouse
   reports, unplugging / replugging the mouse
2. hubs and drives: keyboard and mouse behind a hub, a nested hub with a flash
   drive (FAT32, mounted under /media, read + write, unplugged at runtime) and
   a 4 KiB-sector drive on a root port
usage: scripts/usb-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, struct, subprocess, sys, tempfile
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
expect(("i8042: skipped (firmware absent)" in log or
        "i8042: skipped (unresponsive)" in log or "PS/2 mys: nenalezena" in log)
       and "PS/2 mys: pripravena" not in log,
       "machine has no active PS/2 controller")
expect("[usb] xHCI" in log, "xHCI controller started (BIOS handoff, reset, rings)")
expect("ci@usb-pc /Users/ci >" in log, "first-boot setup and login typed on the USB keyboard")
expect("Klavesnice_USB:/?" in log.split("echo Klavesnice_USB:/?", 1)[-1], "shifted characters over USB")
blocks = log.split("radic(u) xHCI,")[1:]          # one block per "usb" command
first = blocks[0] if blocks else ""
mouse_line = [l for l in first.splitlines() if " mys " in l]
expect(bool(mouse_line) and not mouse_line[0].rstrip().endswith(" 0 hlaseni"), "USB mouse reports arrive")
expect(len(blocks) >= 3 and blocks[1].lstrip().startswith("1 zarizeni"), "unplugged mouse is removed")
expect(blocks[2].lstrip().startswith("2 zarizeni") and " mys " in blocks[2], "replugged mouse is enumerated again (hot-plug)")

# ---- 2. hubs and drives
def fat_image(path, label, files):
    subprocess.run(["qemu-img", "create", "-f", "raw", str(path), "64M"], check=True, capture_output=True)
    subprocess.run(["sgdisk", "-n", "1:2048:+62M", "-t", "1:0700", str(path)], check=True, capture_output=True)
    # Format a separate image of the exact partition length. Formatting
    # directly at an offset can include the trailing GPT and alignment gap
    # in the BPB volume length, which a bounds-checking driver must reject.
    with path.open("rb") as disk:
        disk.seek(512)
        header = disk.read(512)
        assert header[:8] == b"EFI PART"
        table = struct.unpack_from("<Q", header, 72)[0]
        disk.seek(table * 512)
        entry = disk.read(128)
        first, last = struct.unpack_from("<QQ", entry, 32)
    assert first == 2048 and first <= last
    sectors = last - first + 1
    part = work / (path.name + ".part")
    with part.open("wb") as file:
        file.truncate(sectors * 512)
    subprocess.run(["mformat", "-i", str(part), "-F", "-v", label, "::"], check=True)
    for name, text in files.items():
        (work / name).write_text(text)
        subprocess.run(["mcopy", "-i", str(part), str(work / name), "::/" + name], check=True)
    with part.open("rb") as file:
        bpb = file.read(512)
        bps = struct.unpack_from("<H", bpb, 11)[0]
        total = struct.unpack_from("<I", bpb, 32)[0] or struct.unpack_from("<H", bpb, 19)[0]
        print(f"  FAT32 fixture: BPB={total} sectors, partition={sectors} sectors, BPS={bps}")
        assert bps == 512 and 0 < total <= sectors
        assert part.stat().st_size == sectors * 512
        file.seek(0)
        with path.open("r+b") as disk:
            disk.seek(first * 512)
            shutil.copyfileobj(file, disk)
    part.unlink()
flash = work / "flash.img"; fat_image(flash, "FLASH", {"hello.txt": "Ahoj z flashky\n"})
big = work / "big4k.img"
subprocess.run(["qemu-img", "create", "-f", "raw", str(big), "64M"], check=True, capture_output=True)
img2 = work / "disk2.img"; shutil.copyfile(DISK, img2)
# the 4 KiB drive sits on root port 2 and is found first: usb0; the flash drive is usb1
script = ("ci\nheslo1\nheslo1\nhub-pc\n\n{w:3}ci\nheslo1\n{w:4}"
          "usb\n{w:1}cat /media/usb1p1/hello.txt\n{w:1}echo z_EnoaOS > /media/usb1p1/novy.txt\n{w:2}"
          "disktest usb0\n{w:4}"
          "{!device_del st}{w:3}ls /media\n{w:1}usb\n{w:1}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "h"), "--disk", str(img2), "--no-ps2", "--usb-bare",
                "--device", "usb-hub,bus=xhci.0,port=1,id=hub1", "--device", "usb-kbd,bus=xhci.0,port=1.1",
                "--device", "usb-mouse,bus=xhci.0,port=1.2", "--device", "usb-hub,bus=xhci.0,port=1.3,id=hub2",
                "--qdrive", f"if=none,id=fl,format=raw,file={flash}", "--device", "usb-storage,bus=xhci.0,port=1.3.2,drive=fl,id=st",
                "--qdrive", f"if=none,id=bg,format=raw,file={big}",
                "--device", "usb-bot,bus=xhci.0,port=2,id=bot",
                "--device", "scsi-hd,bus=bot.0,drive=bg,logical_block_size=4096,physical_block_size=4096",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "20", "--end-wait", "2", "--", script],
               check=True, timeout=300)
log = (work / "h.serial.txt").read_text(errors="replace")
expect("ci@hub-pc /Users/ci >" in log, "setup and login typed on a USB keyboard behind a hub")
expect("port 5.3: USB 2 hub" in log or ".3: USB 2 hub" in log, "nested hub enumerated")
expect(" mys " in log.split("radic(u) xHCI,")[1], "mouse behind a hub")
expect("port 5.3.2: disk usb1" in log, "flash drive behind two hubs")
expect("usb1p1 (fat32) pripojen do /media/usb1p1" in log, "its FAT32 partition mounted under /media")
expect("Ahoj z flashky" in log, "file read from the flash drive")
out = subprocess.run(["mtype", "-i", f"{flash}@@1M", "::/novy.txt"], capture_output=True, text=True).stdout
expect("z_EnoaOS" in out, "file written to the flash drive (checked on the host)")
expect("usb0: test disku prosel (sektor 4096 B)" in log, "4 KiB-sector USB drive read/write")
expect("/media/usb1p1 odpojen" in log, "unplugged flash drive is unmounted")
after = log.rsplit("ls /media\n", 1)[-1].split("> usb", 1)[0]
expect("usb1p1" not in after and "nenalezen" not in after, "nothing left under /media after unplug")
shutil.rmtree(work, ignore_errors=True)
print("usb test passed")
