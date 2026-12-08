#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Full-screen editor end to end: typing with auto-indent and brace outdent,
save, reopen, go to line, cursor keys, cut/paste/duplicate, undo, find,
and the quit guard for unsaved changes. The saved file is read back from
the disk image.
usage: scripts/edit-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import shutil, subprocess, sys, tempfile
from pathlib import Path

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
img = work / "disk.img"; shutil.copyfile(DISK, img)
K = lambda k: "{!sendkey %s}" % k
LB, RB = K("shift-bracket_left"), K("shift-bracket_right")
script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:6}"
          "edit test.c\n{w:2}"
          # int main() {  /  return 42;  /  }
          "int main" + K("shift-9") + K("shift-0") + " " + LB + "\n" + "return 42;\n" + RB +
          K("ctrl-s") + "{w:1}" + K("ctrl-q") + "{w:1}"
          "edit test.c\n{w:2}"
          # line 2: duplicate it, change the copy to 43 via End + Left Left
          + K("down") + K("ctrl-d") + K("end") + K("left") + K("backspace") + K("backspace") + "43"
          # cut line 1 and paste it at the end above the brace, then undo the paste
          + K("ctrl-t") + K("ctrl-k") + K("ctrl-b") + K("ctrl-u") + K("ctrl-z")
          # find "42" and delete it with Del Del, type 7
          + K("ctrl-f") + "{w:0.5}42\n" + K("delete") + K("delete") + "7"
          # go to line 1, type a comment, Tab
          + K("ctrl-g") + "{w:0.5}1\n" + K("home") + "// x" + K("tab") + "y\n"
          + K("ctrl-q") + "{w:0.5}"            # unsaved: first ^Q only warns
          + K("ctrl-s") + "{w:1}" + K("ctrl-q") + "{w:1}"
          "edit novy.txt\n{w:2}abc" + K("ctrl-q") + K("ctrl-q") + "{w:1}"   # discard
          "ls\n{w:2}edit test.c\n{w:3}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "s"), "--disk", str(img),
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", "2", "--", script],
               check=True, timeout=400)
got = subprocess.run(["mtype", "-i", f"{img}@@1M", "::/home/ci/test.c"], capture_output=True, text=True).stdout
want = "// x    y\n    return 7;\n    return 43;\n}\n"
log = (work / "s.serial.txt").read_text(errors="replace")
ok = got == want
missing = subprocess.run(["mtype", "-i", f"{img}@@1M", "::/home/ci/novy.txt"], capture_output=True).returncode != 0
print("  %s  saved file matches (auto-indent, outdent, dup, cut, undo, find, goto, tab)" % ("OK  " if ok else "FAIL"))
print("  %s  ^Q^Q discards a new file without writing it" % ("OK  " if missing else "FAIL"))
shutil.copyfile(work / "s.png", "/tmp/edit-test.png") if (work / "s.png").exists() else None
if not (ok and missing):
    print("---- got ----\n" + repr(got)); print("---- serial tail ----\n" + log[-3000:]); sys.exit(1)
print("edit-test: OK (screen: /tmp/edit-test.png)")
