#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Fetch two versions of a project from a guest with no external NIC."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    disk = work / "disk.img"
    shutil.copyfile(sys.argv[1], disk)
    for name, target, data in [
        ("domains", "/etc/studio.domains", "muj-projekt.cz\n"),
        ("page", "/index.htm", "studio-first-response\n"),
    ]:
        source = work / name
        source.write_text(data)
        subprocess.run(["mcopy", "-o", "-i", f"{disk}@@1M", str(source), "::" + target], check=True)
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "bg preview /index.htm\n{w:2}fetch http://muj-projekt.cz:8080/\n{w:2}"
              "echo studio-second-response > /index.htm\nfetch http://muj-projekt.cz:8080/\n{w:3}")
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work/"guest"), "--disk", str(disk),
                    "--nic", "none", "--ovmf-code", sys.argv[2], "--ovmf-vars", sys.argv[3],
                    "--boot-wait", "18", "--", script], check=True, timeout=180)
    log = (work/"guest.serial.txt").read_text(errors="replace")
    if "studio-first-response" not in log or log.count("studio-second-response") < 2:
        sys.exit(log)
    print("PASS: offline project hostname, listener and refreshed HTML")
