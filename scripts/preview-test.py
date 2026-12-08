#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Local project preview with no external NIC: a project domain from
/etc/studio.domains, a folder served with index.html, content types,
subfolders, folder redirect and listing, 404, refusal of "..", a page
re-read after saving, several connections at once, and a single-file mode.
usage: scripts/preview-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    disk = work / "disk.img"
    shutil.copyfile(sys.argv[1], disk)
    i = f"{disk}@@1M"
    for d in ("/web", "/web/css", "/web/docs"):
        subprocess.run(["mmd", "-i", i, "::" + d], check=True)
    for name, target, data in [
        ("domains", "/etc/studio.domains", "muj-projekt.cz\nshop.local\n"),
        ("index", "/web/index.html", "<h1>studio-first-response</h1>\n"),
        ("css", "/web/css/style.css", "body{color:#123456}\n"),
        ("doc", "/web/docs/a.txt", "dokument-a\n"),
        ("single", "/web/solo.html", "solo-page\n"),
    ]:
        source = work / name
        source.write_text(data)
        subprocess.run(["mcopy", "-o", "-i", i, str(source), "::" + target], check=True)
    U = "http://muj-projekt.cz:8080"
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "bg preview /web\n{w:2}"
              f"fetch {U}/\n{{w:2}}"
              f"fetch -i {U}/css/style.css\n{{w:2}}"
              f"fetch {U}/docs\n{{w:2}}"
              f"fetch {U}/docs/\n{{w:2}}"
              f"fetch {U}/chybi.html\n{{w:2}}"
              f"fetch {U}/docs/../../etc/passwd\n{{w:2}}"
              "echo studio-second-response > /web/index.html\n"
              f"fetch http://shop.local:8080/\n{{w:2}}"
              f"bg fetch {U}/docs/a.txt\nbg fetch {U}/docs/a.txt\nbg fetch {U}/docs/a.txt\n{{w:3}}"
              "bg preview /web/solo.html 9090\n{w:2}"
              "fetch http://127.0.0.1:9090/\n{w:2}"
              "fetch http://127.0.0.1:9090/css/style.css\n{w:3}")
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "guest"), "--disk", str(disk),
                    "--nic", "none", "--ovmf-code", sys.argv[2], "--ovmf-vars", sys.argv[3],
                    "--boot-wait", "18", "--", script], check=True, timeout=240)
    log = (work / "guest.serial.txt").read_text(errors="replace").replace("\r", "")
    checks = [
        ("index.html served for / through the project domain", "studio-first-response" in log),
        ("CSS with its content type", "text/css" in log and "color:#123456" in log),
        ("folder without slash redirects", "301" in log),
        ("folder listing links its files", 'href="a.txt"' in log),
        ("missing file is 404", "404" in log),
        ('".." is refused', "400" in log and "root:" not in log),
        ("second domain and the saved page re-read", "studio-second-response" in log),
        ("three parallel requests all answered", log.count("dokument-a") >= 3),
        ("single-file mode on another port, folder files beside it", "solo-page" in log and log.count("color:#123456") >= 2),
    ]
    bad = [name for name, ok in checks if not ok]
    for name, ok in checks:
        print(("  OK    " if ok else "  FAIL  ") + name)
    if bad:
        sys.exit(log[-4000:])
    print("PASS: local project preview")
