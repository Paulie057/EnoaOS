#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Enoa Studio (`code`) end to end with no external NIC: opening a folder
creates studio.conf, registers the project domain and starts the local
server; the preview renders the page and refreshes on save; Ctrl+N makes a
file, Ctrl+R runs it with Lua; the server keeps running after quitting.
usage: scripts/code-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    disk = work / "disk.img"
    shutil.copyfile(sys.argv[1], disk)
    i = f"{disk}@@1M"
    subprocess.run(["mmd", "-i", i, "::/web"], check=True)
    page = work / "index.html"
    page.write_text("<!doctype html><html><head><title>Muj web</title><style>h1{color:red}</style></head>\n"
                    "<body>\n<h1>Vitejte &#x2605;</h1>\n<p>Prvni <b>odstavec</b> &amp; odkaz <a href=\"/o.html\">o nas</a>.</p>\n"
                    "<ul><li>jedna</li><li>dva</li></ul>\n</body></html>\n")
    subprocess.run(["mcopy", "-o", "-i", i, str(page), "::/web/index.html"], check=True)
    K = lambda k: "{!sendkey %s}" % k
    AMP = K("shift-7")
    LP, RP, LT, GT, STAR, Q = K("shift-9"), K("shift-0"), K("shift-comma"), K("shift-dot"), K("shift-8"), K("shift-apostrophe")
    script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:4}"
              "code /web\n{w:5}"
              # end of index.html, add a paragraph with an entity, save -> preview refresh
              + K("ctrl-b") + K("up") + K("end") + "\n" + LT + "p" + GT + "ulozeno " + AMP + "lt;ok" + AMP + "gt;" + LT + "/p" + GT
              + K("ctrl-s") + "{w:3}"
              + K("ctrl-n") + "{w:1}novy.html\n{w:2}!" + K("tab") + K("ctrl-z")
              + K("backspace") + LT + "!html" + K("tab") + "Ukazka" + K("ctrl-s")
              # new Lua file, run it
              + K("ctrl-n") + "{w:1}app.lua\n{w:2}"
              + "d" + K("ctrl-y") + K("ctrl-y") + K("ctrl-y") + K("ctrl-z")
              + "print" + LP + Q + "vystup-z-lua" + Q + ", 6 " + STAR + " 7" + RP
              + K("ctrl-r") + "{w:5}" + "\n{w:2}"
              # file tree: focus, go to the top (index.html), open it
              + K("ctrl-e") + K("home") + "\n{w:2}"
              + K("ctrl-q") + "{w:2}"
              + "fetch http://web.local:8080/\n{w:3}")
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "guest"), "--disk", str(disk),
                    "--nic", "none", "--ovmf-code", sys.argv[2], "--ovmf-vars", sys.argv[3],
                    "--boot-wait", "18", "--end-wait", "2", "--", script], check=True, timeout=300)
    log = (work / "guest.serial.txt").read_text(errors="replace").replace("\r", "")
    mt = lambda p: subprocess.run(["mtype", "-i", i, "::" + p], capture_output=True, text=True).stdout
    conf, domains, index, app = mt("/web/studio.conf"), mt("/etc/studio.domains"), mt("/web/index.html"), mt("/web/app.lua")
    if (work / "guest.png").exists(): shutil.copyfile(work / "guest.png", "/tmp/code-test.png")
    checks = [
        ("studio.conf created with the project domain", "domain=web.local" in conf and "port=8080" in conf),
        ("domain registered in /etc/studio.domains", "web.local" in domains.split()),
        ("preview renders entities and lists (★, bullets)", "★" in log and "•" in log),
        ("saved edit reaches the preview", "<ok>" in log and "<p>ulozeno &lt;ok&gt;</p>" in index),
        ("unsaved HTML preview visible", "Rozepsany nahled" in log),
        ("HTML shortcut and undo", "<!doctype html>" in mt("/web/novy.html") and
         "<body>\n    Ukazka\n</body>" in mt("/web/novy.html")),
        ("Ctrl+N created app.lua", app.strip() == 'print("vystup-z-lua", 6 * 7)'),
        ("Ctrl+R ran it with Lua", "vystup-z-lua\t42" in log and "konec s kodem 0" in log),
        ("server keeps running after Ctrl+Q", "Server projektu bezi dal" in log and log.count("ulozeno &lt;ok&gt;") >= 1),
    ]
    for name, ok in checks:
        print(("  OK    " if ok else "  FAIL  ") + name)
    if not all(ok for _, ok in checks):
        print("---- index ----\n" + index + "\n---- conf ----\n" + conf)
        sys.exit(log[-3000:])
    print("PASS: Enoa Studio (screen: /tmp/code-test.png)")
