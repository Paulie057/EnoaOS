#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Runs EnoaOS in headless QEMU and types a script on the keyboard.

  scripts/qemu-scenario.py OUT --disk DISK.img [--cdrom ISO] [--ovmf-code F] [--ovmf-vars F] -- "text{w:5}more\n"

{w:N} waits N seconds. Writes OUT.serial.txt (kernel log) and, if QEMU is
still running at the end, OUT.png (screenshot).
"""
import argparse, os, socket, subprocess, sys, time
ap = argparse.ArgumentParser()
ap.add_argument("out"); ap.add_argument("--disk", action="append", default=[]); ap.add_argument("--cdrom")
ap.add_argument("--e1000",action="store_true")
ap.add_argument("--nic",choices=["e1000","pcnet"],help="attach a user-mode NIC of this model")
ap.add_argument("--mem", default="512"); ap.add_argument("--boot-wait", type=float, default=8)
ap.add_argument("--end-wait", type=float, default=2); ap.add_argument("script", nargs="*")
ap.add_argument("--ovmf-code", default="/usr/share/OVMF/OVMF_CODE_4M.fd")
ap.add_argument("--ovmf-vars", default="/usr/share/OVMF/OVMF_VARS_4M.fd")
# OUT may precede options while the keyboard script follows them after --.
a = ap.parse_intermixed_args()
sock = "/tmp/qmon-%d.sock" % os.getpid()
vars_fd = "/tmp/vars-%d.fd" % os.getpid()
subprocess.run(["cp", a.ovmf_vars, vars_fd], check=True)
cmd = ["qemu-system-x86_64", "-machine", "q35", "-m", a.mem, "-no-reboot", "-display", "none",
       "-drive", "if=pflash,format=raw,readonly=on,file=" + a.ovmf_code,
       "-drive", "if=pflash,format=raw,file=" + vars_fd, "-serial", "file:" + a.out + ".serial.txt",
       "-monitor", "unix:%s,server,nowait" % sock]
if a.e1000: cmd += ["-nic", "user,model=e1000"]
if a.nic: cmd += ["-nic", "user,model=" + a.nic]
for d in a.disk: cmd += ["-drive", "format=raw,file=" + d]
if a.cdrom: cmd += ["-cdrom", a.cdrom, "-boot", "order=d"]
q = subprocess.Popen(cmd)
time.sleep(a.boot_wait)
def mon(c):
    s = socket.socket(socket.AF_UNIX); s.connect(sock); time.sleep(0.05); s.recv(4096)
    s.send((c + "\n").encode()); time.sleep(0.08); s.close()
KEY = {' ': 'spc', '\n': 'ret', '-': 'minus', '.': 'dot', '/': 'slash', ',': 'comma', ';': 'semicolon', '=': 'equal',
       '>': 'shift-dot', '<': 'shift-comma', ':': 'shift-semicolon', '_': 'shift-minus', '!': 'shift-1', '?': 'shift-slash'}
# Scancode injection below uses US key positions. Select US explicitly even
# during first-boot setup, where the normal default is Czech QWERTZ.
mon("sendkey ctrl-alt-u")
for part in " ".join(a.script).split("{w:"):
    if part and part[0].isdigit() and "}" in part:
        sec, part = part.split("}", 1); time.sleep(float(sec))
    for ch in part:
        if q.poll() is not None: break
        k = KEY.get(ch) or ("shift-" + ch.lower() if ch.isupper() else ch)
        mon("sendkey " + k)
time.sleep(a.end_wait)
if q.poll() is None:
    mon("screendump " + a.out + ".ppm"); time.sleep(0.5)
    q.kill(); q.wait()
    try:
        from PIL import Image; Image.open(a.out + ".ppm").save(a.out + ".png")
    except ImportError:
        pass
else:
    print("[qemu exited]", file=sys.stderr)
os.remove(vars_fd)
