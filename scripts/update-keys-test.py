#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Separate trust for update packages and the release gate.

Host: a package signed with the update key verifies; a modified package and
one signed with the license key do not. The release preflight refuses the
development keys (also renamed copies), one key for both jobs and a signing
key that does not match, and accepts throwaway production-like keys.
Kernel (QEMU): `update apply` rejects the modified and the license-signed
package; installing a correctly signed one is covered by test-install.
usage: scripts/update-keys-test.py DISK.img OVMF_CODE OVMF_VARS STAGE_DIR VERSION
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS, STAGE, VERSION = sys.argv[1:6]
PY = sys.executable
ok_all = True
def check(name, ok):
    global ok_all
    print(("  OK    " if ok else "  FAIL  ") + name)
    ok_all &= bool(ok)
run = lambda *a: subprocess.run([PY, *a], capture_output=True, text=True)

with tempfile.TemporaryDirectory() as directory:
    w = Path(directory)
    def build(key, out):
        r = run("tools/enoa-update.py", "build", "--key", key, "--version", VERSION, "--root", STAGE, "--out", str(out))
        assert r.returncode == 0, r.stderr
    build("keys/dev/update/private.pem", w / "valid.enu")
    build("keys/dev/private.pem", w / "licsig.enu")
    data = bytearray((w / "valid.enu").read_bytes()); data[4096] ^= 0x40
    (w / "tampered.enu").write_bytes(bytes(data))
    verify = lambda f: run("tools/enoa-update.py", "verify", "--pub", "keys/dev/update/public.key", str(w / f)).returncode
    check("host: package signed with the update key verifies", verify("valid.enu") == 0)
    check("host: modified package rejected", verify("tampered.enu") != 0)
    check("host: package signed only with the license key rejected", verify("licsig.enu") != 0)

    # release preflight
    for name in ("lic", "upd", "other"):
        r = run("tools/enoa-license.py", "keygen", "--out", str(w / name)); assert r.returncode == 0, r.stderr
    shutil.copyfile("keys/dev/update/public.key", w / "renamed-prod.key")
    pre = lambda lp, up, uk: run("tools/release-check.py", "preflight", "--license-pub", lp, "--update-pub", up, "--update-key", uk)
    check("preflight: development keys refused",
          pre("keys/dev/public.key", "keys/dev/update/public.key", "keys/dev/update/private.pem").returncode != 0)
    check("preflight: renamed development key still refused",
          pre(str(w / "lic/public.key"), str(w / "renamed-prod.key"), "keys/dev/update/private.pem").returncode != 0)
    check("preflight: missing production key refused",
          pre(str(w / "lic/public.key"), str(w / "nothing.key"), str(w / "upd/private.pem")).returncode != 0)
    check("preflight: one key for licenses and updates refused",
          pre(str(w / "lic/public.key"), str(w / "lic/public.key"), str(w / "lic/private.pem")).returncode != 0)
    check("preflight: signing key of another pair refused",
          pre(str(w / "lic/public.key"), str(w / "upd/public.key"), str(w / "other/private.pem")).returncode != 0)
    good = pre(str(w / "lic/public.key"), str(w / "upd/public.key"), str(w / "upd/private.pem"))
    check("preflight: separate production keys accepted", good.returncode == 0)
    check("preflight output shows fingerprints only", "PRIVATE" not in good.stdout + good.stderr)
    check("scan: kernel embeds the development update key (dev build)",
          run("tools/release-check.py", "scan", "build/kernel.elf", "--expect-update", "keys/dev/update/public.key").returncode != 0)

    # in the kernel
    img = w / "disk.img"; shutil.copyfile(DISK, img)
    i = f"{img}@@1M"
    subprocess.run(["mmd", "-i", i, "::/pkg"], check=True)
    for f in ("tampered.enu", "licsig.enu"):
        subprocess.run(["mcopy", "-i", i, str(w / f), "::/pkg/" + f], check=True)
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "update apply /pkg/tampered.enu\n{w:4}update apply /pkg/licsig.enu\n{w:4}update\n{w:2}")
    subprocess.run([PY, "scripts/qemu-scenario.py", str(w / "guest"), "--disk", str(img), "--nic", "none",
                    "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "18", "--end-wait", "2", "--", script],
                   check=True, timeout=240)
    log = (w / "guest.serial.txt").read_text(errors="replace").replace("\r", "")
    check("kernel: modified and license-signed packages rejected", log.count("neplatny podpis") >= 2)
    check("kernel: system files untouched (no update installed)", "aktualizace nainstalovana" not in log.lower())
    check("kernel: `update` names the update key as development", "klic aktualizaci" in log and "VYVOJOVY" in log)
    if not ok_all:
        sys.exit(log[-3000:])
print("PASS: update key separation and release gate")
