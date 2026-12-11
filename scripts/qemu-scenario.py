#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Runs EnoaOS in headless QEMU and types a script on the keyboard.

  scripts/qemu-scenario.py OUT --disk DISK.img [--cdrom ISO] [--ovmf-code F] [--ovmf-vars F] -- "text{w:5}more\n"

{w:N} waits N seconds. Writes OUT.serial.txt (kernel log) and, if QEMU is
still running at the end, OUT.png (screenshot).
"""
import argparse, os, socket, subprocess, sys, time
from pathlib import Path
ap = argparse.ArgumentParser()
ap.add_argument("out"); ap.add_argument("--disk", action="append", default=[]); ap.add_argument("--cdrom")
ap.add_argument("--e1000",action="store_true")
ap.add_argument("--nic",choices=["e1000","e1000e","pcnet","rtl8139","none"],help="attach a user-mode NIC of this model")
ap.add_argument("--usb", action="store_true", help="xHCI with a USB keyboard and mouse (keys go to the USB keyboard)")
ap.add_argument("--no-ps2", action="store_true", help="machine without an i8042 controller, like many new PCs")
ap.add_argument("--nvme", action="append", default=[], help="attach a raw image as an NVMe disk")
ap.add_argument("--nvme4k", action="append", default=[], help="attach a raw image as an NVMe disk with 4 KiB sectors")
ap.add_argument("--usb-stick", help="raw image (e.g. the ISO) as a bootable USB flash drive; implies --usb")
ap.add_argument("--device", action="append", default=[], help="extra -device (repeatable)")
ap.add_argument("--hda", action="store_true", help="ICH9 HDA with duplex codec and silent host backend")
ap.add_argument("--audio-wav", help="capture guest AC97 output in a WAV file")
ap.add_argument("--qdrive", action="append", default=[], help="extra -drive (repeatable)")
ap.add_argument("--usb-bare", action="store_true", help="xHCI controller only, devices come from --device")
ap.add_argument("--secure-boot", action="store_true", help="SMM machine for OVMF_CODE_4M.secboot.fd (pass enrolled vars)")
ap.add_argument("--vars-persist", help="use this UEFI variable store directly (kept between runs)")
ap.add_argument("--smp", default=os.environ.get("ENOA_SMP", "1"), help="number of CPUs (default: $ENOA_SMP or 1)")
ap.add_argument("--cpu-model", help="optional explicit QEMU CPU model (default: QEMU default)")
ap.add_argument("--mem", default="512"); ap.add_argument("--boot-wait", type=float, default=8)
ap.add_argument("--end-wait", type=float, default=2); ap.add_argument("script", nargs="*")
ap.add_argument("--ovmf-code", default="/usr/share/OVMF/OVMF_CODE_4M.fd")
ap.add_argument("--ovmf-vars", default="/usr/share/OVMF/OVMF_VARS_4M.fd")
# OUT may precede options while the keyboard script follows them after --.
a = ap.parse_intermixed_args()
sock = "/tmp/qmon-%d.sock" % os.getpid()
vars_fd = "/tmp/vars-%d.fd" % os.getpid()
if a.vars_persist:
    if not os.path.exists(a.vars_persist): subprocess.run(["cp", a.ovmf_vars, a.vars_persist], check=True)
    vars_fd = a.vars_persist
else:
    subprocess.run(["cp", a.ovmf_vars, vars_fd], check=True)
cmd = ["qemu-system-x86_64", "-machine", "q35" + (",i8042=off" if a.no_ps2 else "") + (",smm=on" if a.secure_boot else ""), "-m", a.mem, "-smp", a.smp, "-no-reboot", "-display", "none",
       "-drive", "if=pflash,format=raw,readonly=on,file=" + a.ovmf_code,
       "-drive", "if=pflash,format=raw,file=" + vars_fd, "-serial", "file:" + a.out + ".serial.txt",
       "-monitor", "unix:%s,server,nowait" % sock]
if a.cpu_model: cmd += ["-cpu", a.cpu_model]
if a.secure_boot: cmd += ["-global", "driver=cfi.pflash01,property=secure,value=on"]
if a.e1000: cmd += ["-nic", "user,model=e1000"]
if a.nic == "none": cmd += ["-nic", "none"]
elif a.nic: cmd += ["-nic", "user,model=" + a.nic]
for d in a.disk: cmd += ["-drive", "format=raw,file=" + d]
for i, d in enumerate(a.nvme):
    cmd += ["-drive", "if=none,id=nvm%d,format=raw,file=%s" % (i, d), "-device", "nvme,serial=ENOA%04d,drive=nvm%d" % (i, i)]
for i, d in enumerate(a.nvme4k):
    cmd += ["-drive", "if=none,id=nvk%d,format=raw,file=%s" % (i, d), "-device",
            "nvme,serial=ENOK%04d,drive=nvk%d,logical_block_size=4096,physical_block_size=4096" % (i, i)]
if a.usb_stick: a.usb = True
if a.usb_bare: cmd += ["-device", "qemu-xhci,id=xhci"]
if a.usb: cmd += ["-device", "qemu-xhci,id=xhci", "-device", "usb-kbd,bus=xhci.0,id=ukbd", "-device", "usb-mouse,bus=xhci.0,id=umouse"]
if a.usb_stick:
    cmd += ["-drive", "if=none,id=stick,format=raw,file=" + a.usb_stick, "-device", "usb-storage,bus=xhci.0,drive=stick,bootindex=0"]
if a.cdrom: cmd += ["-cdrom", a.cdrom, "-boot", "order=d"]
for d in a.qdrive: cmd += ["-drive", d]          # after the built-in controllers, so their buses exist
for d in a.device: cmd += ["-device", d]
if a.hda: cmd += ["-audiodev", "none,id=hda-audio", "-device", "ich9-intel-hda,id=hda", "-device", "hda-duplex,bus=hda.0,audiodev=hda-audio"]
if a.audio_wav: cmd += ["-audiodev", "wav,id=welcome,path=" + a.audio_wav, "-device", "AC97,audiodev=welcome"]
q = subprocess.Popen(cmd)
time.sleep(a.boot_wait)
def mon(c):
    s = socket.socket(socket.AF_UNIX); s.connect(sock); time.sleep(0.05); s.recv(4096)
    s.send((c + "\n").encode()); time.sleep(0.08); s.close()
KEY = {'(': 'shift-9', ')': 'shift-0', '"': 'shift-apostrophe', "'": 'apostrophe', ' ': 'spc', '\n': 'ret', '-': 'minus', '.': 'dot', '/': 'slash', ',': 'comma', ';': 'semicolon', '=': 'equal',
       '>': 'shift-dot', '<': 'shift-comma', ':': 'shift-semicolon', '_': 'shift-minus', '!': 'shift-1', '?': 'shift-slash'}
# Scancode injection below uses US key positions. Select US explicitly even
# during first-boot setup, where the normal default is Czech QWERTZ.
mon("sendkey ctrl-alt-u")
import re
# {w:N} waits N seconds, {m:DX,DY} moves the mouse, {!CMD} runs a monitor command
for part in re.split(r"(\{[wm]:[-0-9.,]+\}|\{log:[0-9]+:[^}]+\}|\{![^}]*\})", " ".join(a.script)):
    if part.startswith("{!"): mon(part[2:-1]); continue
    if part.startswith("{w:"): time.sleep(float(part[3:-1])); continue
    if part.startswith("{log:"):
        seconds, needle = part[5:-1].split(":", 1)
        deadline = time.monotonic() + int(seconds)
        log_path = Path(a.out + ".serial.txt")
        while True:
            log = log_path.read_text(errors="replace") if log_path.exists() else ""
            if needle in log:
                break
            if q.poll() is not None or time.monotonic() >= deadline:
                if q.poll() is None: q.kill(); q.wait()
                if not a.vars_persist and os.path.exists(vars_fd): os.remove(vars_fd)
                print(log[-16000:], file=sys.stderr)
                sys.exit("Timed out waiting for guest serial marker: " + needle)
            time.sleep(0.5)
        continue
    if part.startswith("{m:"):
        dx, dy = part[3:-1].split(","); mon("mouse_move %s %s" % (dx, dy)); continue
    for ch in part:
        if q.poll() is not None: break
        k = KEY.get(ch) or ("shift-" + ch.lower() if ch.isupper() else ch)
        mon("sendkey " + k)
time.sleep(a.end_wait)
if q.poll() is None:
    mon("screendump " + a.out + ".ppm"); time.sleep(0.5)
    if a.audio_wav:
        mon("quit")
        try: q.wait(timeout=5)
        except subprocess.TimeoutExpired: q.kill(); q.wait()
    else: q.kill(); q.wait()
    try:
        from PIL import Image; Image.open(a.out + ".ppm").save(a.out + ".png")
    except ImportError:
        pass
else:
    print("[qemu exited]", file=sys.stderr)
if not a.vars_persist: os.remove(vars_fd)
