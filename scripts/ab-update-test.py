#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""A/B updates that survive power loss, on throwaway disk copies.

Group "flow": update into slot a -> trial start -> confirmed -> new files
visible; a torn boot-state write falls back to the older copy; rollback
starts the original system again.
Group "power": the update is cut off (the kernel halts like a power loss,
development builds only, via /EnoaOS/update-fault) before the slot is
written, in the middle of it, before verification and after the state is
committed; and a new system that never confirms its start. After every
restart either the complete old or the complete new system must start,
without repairing the disk by hand.
usage: scripts/ab-update-test.py DISK.img OVMF_CODE OVMF_VARS STAGE_DIR GROUP...
"""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS, STAGE = sys.argv[1:5]
GROUPS = sys.argv[5:] or ["flow", "power"]
WIZARD = "ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
LOGIN = "ci\nheslo1\n{w:4}"
fails = 0

def check(name, ok, log=""):
    global fails
    print(("  OK    " if ok else "  FAIL  ") + name, flush=True)
    if not ok:
        fails += 1
        print(log[-2500:])

with tempfile.TemporaryDirectory() as d:
    w = Path(d)
    # update package: the staged system plus a marker that tells the copies apart
    stage = w / "stage"; shutil.copytree(STAGE, stage)
    (stage / "system" / "ab-marker.txt").write_text("nova-verze\n")
    subprocess.run([sys.executable, "tools/enoa-update.py", "build", "--key", "keys/dev/update/private.pem",
                    "--version", "9.0.0", "--root", str(stage), "--out", str(w / "pkg.enu")], check=True, capture_output=True)

    def fresh(name):
        img = w / f"{name}.img"; shutil.copyfile(DISK, img)
        marker = w / "m"; marker.write_text("puvodni\n")
        subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(marker), "::/system/ab-marker.txt"], check=True)
        subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(w / "pkg.enu"), "::/pkg.enu"], check=True)
        return img

    def set_fault(img, text):
        if text is None:
            subprocess.run(["mdel", "-i", f"{img}@@1M", "::/EnoaOS/update-fault"], capture_output=True)
        else:
            f = w / "fault"; f.write_text(text + "\n")
            subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(f), "::/EnoaOS/update-fault"], check=True)

    def boot(img, script, wait=15):
        subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(w / "g"), "--disk", str(img), "--nic", "none",
                        "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", str(wait), "--end-wait", "2", "--", script],
                       check=True, timeout=200, capture_output=True)
        return (w / "g.serial.txt").read_text(errors="replace").replace("\r", "")

    def started(log):
        m = re.search(r"system ze slotu (\w)( \(zkusebni start\))?", log)
        return ("legacy", False) if not m else (m.group(1), bool(m.group(2)))
    marker = lambda log: "nova-verze" if "\nnova-verze" in log else "puvodni" if "\npuvodni" in log else "?"
    up = lambda log: "Ahoj ci!" in log or "prvni spusteni" in log

    if "flow" in GROUPS:
        img = fresh("flow")
        log = boot(img, WIZARD + "update apply /pkg.enu\n{w:6}cat /system/ab-marker.txt\n{w:1}update\n{w:2}", 18)
        check("apply writes slot a and offers it; running system unchanged",
              "Aktualizovano na 9.0.0" in log and marker(log) == "puvodni" and "ceka na start: a" in log, log)
        log = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}update\n{w:2}")
        check("restart: trial start of slot a, confirmed, new files visible",
              started(log) == ("a", True) and "start potvrzen: slot a" in log and marker(log) == "nova-verze" and "aktivni             : a" in log, log)
        # boot menu: Space opens it, 3 = diagnostics, any key back, 2 = previous system just this once
        keys = "".join("{!sendkey spc}{w:0.2}" for _ in range(12)) + "{w:2}3{w:2}x{w:1}2{w:22}"
        subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(w / "g"), "--disk", str(img), "--nic", "none",
                        "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "1", "--end-wait", "2", "--", keys + "{!sendkey ctrl-alt-u}{w:1}\n{w:3}" + LOGIN + "cat /system/ab-marker.txt\n{w:1}"],
                       check=True, timeout=200, capture_output=True)
        log = (w / "g.serial.txt").read_text(errors="replace").replace("\r", "")
        check("boot menu: diagnostics shows both state copies, 'previous' starts the original system once",
              "Diagnostika startu" in log and "bootstate.1: seq" in log and "puvodni system (jen tentokrat)" in log
              and started(log) == ("legacy", False) and marker(log) == "puvodni", log)
        # torn write of the newest state copy: the older copy (a pending) still leads to a good system
        copies = []
        for i in (0, 1):
            data = subprocess.run(["mtype", "-i", f"{img}@@1M", f"::/EnoaOS/bootstate.{i}"], capture_output=True).stdout
            copies.append(int.from_bytes(data[4:8], "little") if len(data) == 48 else -1)
        newest = 0 if copies[0] > copies[1] else 1
        data = bytearray(subprocess.run(["mtype", "-i", f"{img}@@1M", f"::/EnoaOS/bootstate.{newest}"], capture_output=True).stdout)
        data[10] ^= 0xFF
        (w / "torn").write_bytes(bytes(data))
        subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(w / "torn"), f"::/EnoaOS/bootstate.{newest}"], check=True)
        log = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}update rollback\n{w:3}")
        check("torn state copy ignored: older copy used, slot a starts and is confirmed again",
              started(log)[0] == "a" and marker(log) == "nova-verze" and up(log), log)
        check("rollback selects the original system", "Obnovena verze puvodni" in log, log)
        log = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}")
        check("after rollback the original system starts with its files", started(log) == ("legacy", False) and marker(log) == "puvodni" and up(log), log)

    if "power" in GROUPS:
        for point, expect_new in (("before-files", False), ("after-files 5", False), ("before-verify", False), ("after-state", True)):
            img = fresh(point.replace(" ", "-"))
            set_fault(img, point)
            log = boot(img, WIZARD + "update apply /pkg.enu\n{w:6}", 18)
            cut = "simulovany vypadek proudu (" + point + ")" in log
            set_fault(img, None)
            log = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}update\n{w:2}")
            want = ("a", "nova-verze") if expect_new else ("legacy", "puvodni")
            check(f"power loss {point}: restart gives the complete {'new' if expect_new else 'old'} system",
                  cut and started(log)[0] == want[0] and marker(log) == want[1] and up(log), log)
            if point == "after-files 5":
                log = boot(img, LOGIN + "update apply /pkg.enu\n{w:6}")
                log2 = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}")
                check("after-files 5: the update can simply be applied again", "Aktualizovano na 9.0.0" in log and started(log2)[0] == "a" and marker(log2) == "nova-verze", log + log2)
        img = fresh("no-confirm")
        set_fault(img, "no-confirm")
        log = boot(img, WIZARD + "update apply /pkg.enu\n{w:6}", 18)
        trials = []
        for _ in range(3):
            log = boot(img, LOGIN, 12)
            trials.append(started(log))
        log = boot(img, LOGIN + "cat /system/ab-marker.txt\n{w:1}update\n{w:2}")
        check("new system that never confirms is tried 3 times", trials == [("a", True)] * 3, str(trials))
        check("then the original system starts by itself", started(log) == ("legacy", False) and marker(log) == "puvodni" and up(log), log)
sys.exit(1 if fails else print("PASS: A/B updates (" + ", ".join(GROUPS) + ")"))
