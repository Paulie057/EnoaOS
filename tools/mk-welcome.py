#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generate original startup audio with an optional generic en-GB TTS voice."""
import argparse
import array
import math
import shutil
import subprocess
import tempfile
import wave
from pathlib import Path

RATE = 48000
ap = argparse.ArgumentParser()
ap.add_argument("out", type=Path)
ap.add_argument("--require-voice", action="store_true")
a = ap.parse_args()
voice = []
tts = shutil.which("espeak-ng") or shutil.which("espeak")
if tts:
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / "voice.wav"
        subprocess.run([tts, "-v", "en-gb", "-s", "145", "-p", "38", "-w", str(p),
                        "Welcome home, sir. Your development environment is ready."], check=True)
        with wave.open(str(p), "rb") as f:
            if f.getnchannels() != 1 or f.getsampwidth() != 2:
                raise ValueError("unexpected TTS format")
            source_rate = f.getframerate()
            voice = array.array("h", f.readframes(f.getnframes()))
            if __import__("sys").byteorder != "little":
                voice.byteswap()
        voice = list(voice)
else:
    if a.require_voice:
        ap.error("espeak-ng is required for voice generation")
    source_rate = RATE
    print("No TTS tool: generating original instrumental cue only")

# Independent short electronic chord with a soft attack and long release.
# No sampled music, soundtrack, actor recording or cloned voice.
delay = int(RATE * 0.30)
length = min(RATE * 8, max(RATE * 3, delay + len(voice) * RATE // source_rate + RATE // 3))
out = array.array("h")
for i in range(length):
    t = i / RATE
    envelope = min(1.0, t / .22, (length-i) / (RATE*.45))
    cue = sum(math.sin(2*math.pi*f*t + .08*math.sin(2*math.pi*.8*t)) for f in (110, 164.81, 220, 277.18))
    sample = 460 * envelope * cue
    pos = (i-delay) * source_rate / RATE
    if 0 <= pos < len(voice)-1:
        j = int(pos)
        sample += .68 * (voice[j] + (voice[j+1]-voice[j])*(pos-j))
    out.append(max(-32768,min(32767,round(sample))))
if __import__("sys").byteorder != "little":
    out.byteswap()
a.out.parent.mkdir(parents=True, exist_ok=True)
with wave.open(str(a.out), "wb") as f:
    f.setnchannels(1)
    f.setsampwidth(2)
    f.setframerate(RATE)
    f.writeframes(out.tobytes())
print(f"Generated {length / RATE:.2f}s original startup cue ({'British English synthetic voice' if voice else 'instrumental'})")
