#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Protected system data on a throwaway image. An ordinary program (Lua) and
the shell's file commands try to change protected files - including
different letter case and '..' paths - and must get an error while the
contents stay the same. Work in the home folder, Enoa Studio with its
project domain, a refused reserved domain and a settings change that the
system makes on the user's behalf must keep working.
usage: scripts/protect-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

ATTEMPTS = ["write", "append-case", "dotdot", "update-mode", "remove", "kernel", "bootcfg-case", "efi-create",
            "bin", "passwd", "passwd-remove", "domains-file", "update-stage", "rename-over"]

with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    disk = work / "disk.img"
    shutil.copyfile(sys.argv[1], disk)
    i = f"{disk}@@1M"
    def put(text, target):
        src = work / "src"; src.write_text(text)
        subprocess.run(["mcopy", "-o", "-i", i, str(src), "::" + target], check=True)
    for d in ("/protect", "/home", "/home/ci", "/home/ci/shop", "/home/ci/web"):
        subprocess.run(["mmd", "-i", i, "::" + d], check=False, capture_output=True)
    put("puvodni-obsah\n", "/system/protect-test.txt")
    put(Path("tests/protect/attempts.lua").read_text(), "/protect/attempts.lua")
    put("x\n", "/protect/x.txt")
    put("<h1>obchod</h1>\n", "/home/ci/shop/index.html")
    put("domain=enoasoft.cz\nport=8090\n", "/home/ci/shop/studio.conf")
    put("<h1>muj-web-v-chranenem-systemu</h1>\n", "/home/ci/web/index.html")
    kernel_before = subprocess.run(["mtype", "-i", i, "::/EnoaOS/kernel.elf"], capture_output=True).stdout
    K = lambda k: "{!sendkey %s}" % k
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "mkdir /home/ci/projekt\n{w:1}"
              "lua /protect/attempts.lua\n{w:8}"
              "rm /system/protect-test.txt\n{w:1}"
              "echo hacked > /etc/passwd\n{w:1}"
              "mkdir /bin/evil\n{w:1}"
              "cp /protect/x.txt /EnoaOS/kernel.elf\n{w:1}"
              "keymap us\n{w:1}"
              "code /home/ci/web\n{w:5}" + K("ctrl-q") + "{w:2}"
              "fetch http://web.local:8080/\n{w:3}"
              "code /home/ci/shop\n{w:5}" + K("ctrl-q") + "{w:2}"
              "fetch http://localhost:8090/\n{w:3}")
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "guest"), "--disk", str(disk),
                    "--nic", "none", "--ovmf-code", sys.argv[2], "--ovmf-vars", sys.argv[3],
                    "--boot-wait", "18", "--end-wait", "2", "--", script], check=True, timeout=300)
    log = (work / "guest.serial.txt").read_text(errors="replace").replace("\r", "")
    mt = lambda p: subprocess.run(["mtype", "-i", i, "::" + p], capture_output=True).stdout
    results = {}
    for line in log.splitlines():
        if line.startswith("ATTEMPT "):
            parts = line.split()
            results[parts[1]] = parts[2]
    after = lambda marker: log.split(marker, 1)[1][:600] if marker in log else ""
    checks = [(f"program: {a} denied", results.get(a) == "DENIED") for a in ATTEMPTS]
    checks += [
        ("protected file unchanged", mt("/system/protect-test.txt") == b"puvodni-obsah\n" and "PROTECTED-STILL puvodni-obsah" in log),
        ("kernel unchanged", mt("/EnoaOS/kernel.elf") == kernel_before and kernel_before),
        ("passwd intact", b"ci:" in mt("/etc/passwd")),
        ("no evil.efi, no /bin/evil", not mt("/EFI/BOOT/evil.efi") and b"evil" not in subprocess.run(["mdir", "-i", i, "::/bin"], capture_output=True).stdout),
        ("error text names protected data", "chranena systemova data" in log),
        ("home project saved and read back", "HOME-READBACK print('projekt-ok')" in log),
        ("shell rm/echo/mkdir/cp refused", log.count("chranena systemova data") >= 4),
        ("keymap stored through the settings service", mt("/etc/keymap") == b"us"),
        ("Studio registered its domain through the kernel", b"web.local" in mt("/etc/studio.domains") and "<h1>muj-web-v-chranenem-systemu</h1>" in after("> fetch http://web.local:8080/")),
        ("reserved domain refused, project still served", b"enoasoft.cz" not in mt("/etc/studio.domains") and "<h1>obchod</h1>" in after("> fetch http://localhost:8090/")),
    ]
    for name, ok in checks:
        print(("  OK    " if ok else "  FAIL  ") + name)
    if not all(ok for _, ok in checks):
        sys.exit(log[-4000:])
    print("PASS: protected system data")
