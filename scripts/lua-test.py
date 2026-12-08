#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Lua and the C library end to end: a feature script compared with the
output of a host build of the same Lua release, the interactive REPL with
line editing and history, and 18 files of the official Lua 5.4 test suite.
usage: scripts/lua-test.py DISK.img OVMF_CODE OVMF_VARS LUA_SOURCE_DIR
"""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS, LUASRC = sys.argv[1:5]
work = Path(tempfile.mkdtemp())
img = work / "disk.img"; shutil.copyfile(DISK, img)
i = f"{img}@@1M"
subprocess.run(["mmd", "-i", i, "::/lua-test"], check=True)
files = [Path("tests/lua") / n for n in ("t.lua", "modul.lua", "run_tests.lua")]
files += sorted(Path(LUASRC, "testes").glob("*.lua"))
subprocess.run(["mcopy", "-o", "-i", i, *map(str, files), "::/lua-test/"], check=True)

K = lambda k: "{!sendkey %s}" % k
PLUS, STAR, LP, RP, Q = K("shift-equal"), K("shift-8"), K("shift-9"), K("shift-0"), K("shift-apostrophe")
script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:6}"
          "cd /lua-test\n{w:1}lua t.lua\n{w:25}"
          # REPL: expression, assignment, history recall with Up + edit with Left/Backspace, Ctrl+D exits
          "lua\n{w:3}1 " + PLUS + " 2\n{w:1}x = 20\n{w:1}print" + LP + "x " + STAR + " 2" + RP + "\n{w:1}"
          + K("up") + K("left") + K("backspace") + "3\n{w:1}"
          + "print" + LP + Q + "repl " + Q + " .. _VERSION" + RP + "\n{w:1}"
          + K("ctrl-d") + "{w:2}"
          "lua run_tests.lua\n{w:240}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "s"), "--disk", str(img), "--mem", "512",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", "2", "--", script],
               check=True, timeout=900)
log = (work / "s.serial.txt").read_text(errors="replace").replace("\r", "")
fails = 0
def check(ok, what):
    global fails
    print(("  OK    " if ok else "  FAIL  ") + what)
    fails += not ok

# 1. feature script: identical to the host build except NaN's sign
m = re.search(r"== zakladni\n.*?LUA-TEST-HOTOVO\n", log, re.S)
got = m.group(0) if m else ""
want = Path("tests/lua/t.expected").read_text()
norm = lambda s: [l.replace("-nan", "nan") for l in s.splitlines()]
diff = [(a, b) for a, b in zip(norm(got), norm(want)) if a != b]
check(m and not diff and len(norm(got)) == len(norm(want)), "t.lua matches the host Lua (formatting, math, strings, files, os, require)")
for a, b in diff[:10]: print("      guest: " + a + "\n      host:  " + b)
# 2. REPL
check(re.search(r"^3$", log, re.M) is not None, "REPL prints expression values")
check("\n40\n" in log and "\n60\n" in log, "REPL keeps state; Up recalls history and the line can be edited")
check("repl Lua 5.4" in log, "REPL string expression")
# 3. official test suite
tests = re.findall(r"TEST (\S+)\s+(ok|FAIL.*?) \(", log)
for name, res in tests:
    if res != "ok": print(f"      {name}: {res}")
m = re.search(r"LUA-SUITE (\d+)/(\d+)", log)
check(m and m.group(1) == m.group(2), "official Lua test suite: " + (m.group(0) if m else "did not finish"))
shutil.copyfile(work / "s.serial.txt", "/tmp/lua-test.serial.txt"); shutil.copyfile(work / "s.png", "/tmp/lua-test.png") if (work / "s.png").exists() else None
if fails:
    print("---- serial tail ----\n" + log[-4000:]); sys.exit(1)
print("lua-test: OK")
