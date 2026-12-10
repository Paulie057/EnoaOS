#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Verified boot in QEMU with UEFI Secure Boot on (OVMF secboot build, the
development PK/KEK/db from keys/dev/secureboot enrolled with virt-fw-vars).

With Secure Boot: the original system boots; a changed kernel, a kernel
without signature, a changed RAM disk are refused by EnoaBoot; a loader
signed with a foreign key and an unsigned loader are refused by the
firmware. Without Secure Boot a changed kernel only gets a warning.
usage: scripts/secure-boot-test.py DISK.img LIVE.img UNSIGNED_LOADER OVMF_SECBOOT_CODE OVMF_VARS_TEMPLATE OVMF_CODE
"""
import shutil, struct, subprocess, sys, tempfile
from pathlib import Path

DISK, LIVE, UNSIGNED, SB_CODE, VARS_TEMPLATE, CODE = sys.argv[1:7]
fails = 0
def check(name, ok, log=""):
    global fails
    print(("  OK    " if ok else "  FAIL  ") + name, flush=True)
    if not ok:
        fails += 1; print(log[-2000:])

with tempfile.TemporaryDirectory() as d:
    w = Path(d)
    owner = "8a5e0f01-3a07-4c2b-9a2e-e0a50a5e0001"
    kd = "keys/dev/secureboot"
    sb_vars = w / "vars-sb.fd"
    subprocess.run(["virt-fw-vars", "--input", VARS_TEMPLATE, "--output", str(sb_vars),
                    "--set-pk", owner, f"{kd}/PK.crt", "--add-kek", owner, f"{kd}/KEK.crt",
                    "--add-db", owner, f"{kd}/db.crt", "--secure-boot"], check=True, capture_output=True)

    def image(name, edit=None):
        img = w / f"{name}.img"; shutil.copyfile(DISK, img)
        if edit: edit(img)
        return img
    def put(img, data, target):
        (w / "f").write_bytes(data)
        subprocess.run(["mcopy", "-o", "-i", f"{img}@@1M", str(w / "f"), "::" + target], check=True)
    def get(img, path):
        return subprocess.run(["mtype", "-i", f"{img}@@1M", "::" + path], capture_output=True, check=True).stdout
    def boot(img, secure=True, persist=None):
        args = [sys.executable, "scripts/qemu-scenario.py", str(w / "g"), "--disk", str(img), "--nic", "none",
                "--boot-wait", "10", "--end-wait", "1"]
        args += ["--secure-boot", "--ovmf-code", SB_CODE, "--ovmf-vars", str(sb_vars)] if secure else ["--ovmf-code", CODE]
        if persist: args += ["--vars-persist", str(persist)]
        subprocess.run(args, check=True, timeout=120, capture_output=True)
        return (w / "g.serial.txt").read_text(errors="replace").replace("\r", "")
    started = lambda log: "[EnoaOS] prevzato od zavadece" in log

    def flip_code_byte(img):                       # a valid ELF with one changed instruction byte
        k = bytearray(get(img, "/EnoaOS/kernel.elf"))
        phoff, = struct.unpack_from("<Q", k, 32); phnum, = struct.unpack_from("<H", k, 56)
        for i in range(phnum):
            typ, flags, off, vaddr, pa, fsz, msz, al = struct.unpack_from("<IIQQQQQQ", k, phoff + i * 56)
            if typ == 1 and flags & 1 and fsz > 4096:
                k[off + 2048] ^= 0x01; break
        put(img, bytes(k), "/EnoaOS/kernel.elf")

    log = boot(image("orig"))
    check("Secure Boot on: original system boots, kernel signature verified",
          "Secure Boot: zapnut" in log and "podpis kernel: overen" in log and started(log), log)
    log = boot(image("kmod", flip_code_byte))
    check("changed kernel refused before it runs", "neplatny kernel: podpis nesouhlasi" in log and not started(log), log)
    log = boot(image("nosig", lambda img: subprocess.run(["mdel", "-i", f"{img}@@1M", "::/EnoaOS/kernel.elf.sig"], check=True)))
    check("kernel without signature refused", "neplatny kernel: chybi podpis" in log and not started(log), log)

    live = Path(LIVE).read_bytes(); live_sig = Path(LIVE + ".sig").read_bytes()
    def with_initrd(data):
        return lambda img: (put(img, data, "/EnoaOS/initrd.img"), put(img, live_sig, "/EnoaOS/initrd.img.sig"))
    log = boot(image("initrd-ok", with_initrd(live)))
    check("signed RAM disk accepted", "podpis initrd: overen" in log and started(log), log)
    bad = bytearray(live); bad[len(bad) // 2] ^= 0xFF
    log = boot(image("initrd-bad", with_initrd(bytes(bad))))
    check("changed RAM disk refused", "RAM disk odmitnut" in log and not started(log), log)

    # loaders the firmware must refuse
    subprocess.run(["openssl", "req", "-new", "-x509", "-newkey", "rsa:2048", "-nodes", "-sha256", "-days", "30",
                    "-subj", "/CN=foreign/", "-keyout", str(w / "foreign.key"), "-out", str(w / "foreign.crt")], check=True, capture_output=True)
    subprocess.run(["sbsign", "--key", str(w / "foreign.key"), "--cert", str(w / "foreign.crt"), "--output", str(w / "foreign.efi"), UNSIGNED],
                   check=True, capture_output=True)
    log = boot(image("foreign", lambda img: put(img, (w / "foreign.efi").read_bytes(), "/EFI/BOOT/BOOTX64.EFI")))
    check("loader signed with a foreign key refused by the firmware", "[EnoaBoot 1/8]" not in log and not started(log), log)
    log = boot(image("unsigned", lambda img: put(img, Path(UNSIGNED).read_bytes(), "/EFI/BOOT/BOOTX64.EFI")))
    check("unsigned loader refused by the firmware", "[EnoaBoot 1/8]" not in log and not started(log), log)

    # anti-rollback: the firmware variable keeps the highest security version that started
    def resign(svn):
        def edit(img):
            (w / "k.elf").write_bytes(get(img, "/EnoaOS/kernel.elf"))
            subprocess.run([sys.executable, "tools/enoa-boot-sign.py", "sign", "--key", "keys/dev/boot/private.pem",
                            "--kind", "kernel", "--svn", str(svn), str(w / "k.elf")], check=True)
            put(img, (w / "k.elf.sig").read_bytes(), "/EnoaOS/kernel.elf.sig")
        return edit
    nv = w / "vars-persist.fd"
    roll = image("rollback")
    resign(1)(roll); log = boot(roll, persist=nv)
    check("security version 1 starts and becomes the minimum", "bezpecnostni verze 1)" in log and "nejnizsi bezpecnostni verze je ted 1" in log and started(log), log)
    resign(2)(roll); log = boot(roll, persist=nv)
    check("a kernel with security version 2 raises the minimum", "nejnizsi bezpecnostni verze je ted 2" in log and started(log), log)
    resign(1)(roll); log = boot(roll, persist=nv)
    check("an older, correctly signed kernel (version 1) is refused afterwards",
          "starsi bezpecnostni verze" in log and not started(log), log)

    log = boot(image("kmod-nosb", flip_code_byte), secure=False)
    check("Secure Boot off: changed kernel starts with a warning", "Secure Boot: vypnut" in log and "VAROVANI: kernel" in log and started(log), log)
sys.exit(1 if fails else print("PASS: verified boot with Secure Boot"))
