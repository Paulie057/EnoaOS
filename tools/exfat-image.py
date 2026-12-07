#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Minimal exFAT tool for test images, independent of the kernel driver.

  exfat-image.py create IMG SIZE_MB           GPT disk with one exFAT partition (mkfs.exfat)
  exfat-image.py put IMG PATH FILE [--fat]    add a file (contiguous NoFatChain, or FAT chain)
  exfat-image.py mkdir IMG PATH
  exfat-image.py cat IMG PATH                 print a file
  exfat-image.py ls IMG [PATH]
  exfat-image.py check IMG                    verify set checksums and name hashes

The partition starts at 1 MiB. Paths use '/'. Names are matched case-insensitively (ASCII).
"""
import struct, subprocess, sys, time

OFF = 1 << 20

def step(h, b): return (((h & 1) << 15) + (h >> 1) + b) & 0xFFFF

class Vol:
    def __init__(self, path):
        self.f = open(path, "r+b")
        bs = self.read(0, 512)
        assert bs[3:11] == b"EXFAT   ", "not exFAT"
        self.sec = 1 << bs[108]; self.clu = self.sec << bs[109]
        self.fat_off = struct.unpack_from("<I", bs, 80)[0] * self.sec
        self.heap = struct.unpack_from("<I", bs, 88)[0] * self.sec
        self.count = struct.unpack_from("<I", bs, 92)[0]
        self.root = struct.unpack_from("<I", bs, 96)[0]
        for e in self.entries(self.root, False, None):
            if e[0] == 0x81: self.bm_first, self.bm_len = struct.unpack_from("<I", e, 20)[0], struct.unpack_from("<Q", e, 24)[0]
        self.bitmap = bytearray(self.stream(self.bm_first, False, self.bm_len))

    def read(self, at, n): self.f.seek(OFF + at); return self.f.read(n)
    def write(self, at, data): self.f.seek(OFF + at); self.f.write(data)
    def cpos(self, c): return self.heap + (c - 2) * self.clu
    def fat(self, c): return struct.unpack("<I", self.read(self.fat_off + 4 * c, 4))[0]
    def setfat(self, c, v): self.write(self.fat_off + 4 * c, struct.pack("<I", v))

    def chain(self, first, nofat, size):
        out, c = [], first
        n = (size + self.clu - 1) // self.clu if size is not None else None
        while 2 <= c < self.count + 2 and (n is None or len(out) < n):
            out.append(c)
            c = c + 1 if nofat else self.fat(c)
        return out

    def stream(self, first, nofat, size):
        data = b"".join(self.read(self.cpos(c), self.clu) for c in self.chain(first, nofat, size))
        return data[:size] if size is not None else data

    def entries(self, first, nofat, size):
        data = self.stream(first, nofat, size)
        for i in range(0, len(data), 32):
            if data[i] == 0: return
            yield data[i:i + 32]

    def sets(self, first, nofat, size):
        raw = list(self.entries(first, nofat, size))
        i = 0
        while i < len(raw):
            e = raw[i]
            if e[0] == 0x85:
                n = e[1]; group = raw[i:i + n + 1]
                st = group[1]
                nlen = st[3]
                name = b"".join(g[2:32] for g in group[2:]).decode("utf-16-le")[:nlen]
                yield dict(index=i, group=group, name=name, attr=struct.unpack_from("<H", e, 4)[0],
                           flags=st[1], first=struct.unpack_from("<I", st, 20)[0], size=struct.unpack_from("<Q", st, 24)[0],
                           hash=struct.unpack_from("<H", st, 4)[0], checksum=struct.unpack_from("<H", e, 2)[0])
                i += n + 1
            else: i += 1

    def lookup(self, path):
        first, nofat, size, d = self.root, False, None, None
        for part in [p for p in path.split("/") if p]:
            for s in self.sets(first, nofat, size):
                if s["name"].upper() == part.upper(): d = s; break
            else: return None
            first, nofat, size = d["first"], bool(d["flags"] & 2), d["size"]
        return dict(first=first, nofat=nofat, size=size, set=d)

    def alloc(self, n, contiguous):
        free = [i for i in range(self.count) if not self.bitmap[i // 8] & (1 << (i % 8))]
        if contiguous:
            for k in range(len(free) - n + 1):
                if free[k + n - 1] - free[k] == n - 1: picked = free[k:k + n]; break
            else: raise SystemExit("no contiguous space")
        else: picked = free[:n][::-1] if n > 1 else free[:n]      # deliberately not ascending: a real FAT chain
        for b in picked: self.bitmap[b // 8] |= 1 << (b % 8)
        self.write(self.cpos(self.bm_first), bytes(self.bitmap))
        return [b + 2 for b in picked]

    def add(self, path, data, is_dir=False, fat=False):
        parent, _, name = path.rstrip("/").rpartition("/")
        p = self.lookup(parent) if parent else dict(first=self.root, nofat=False, size=None, set=None)
        size = self.clu if is_dir else len(data)
        n = max(1, (size + self.clu - 1) // self.clu) if size else 0
        clusters = self.alloc(n, not fat) if n else []
        for k, c in enumerate(clusters):
            chunk = (data or b"")[k * self.clu:(k + 1) * self.clu]
            self.write(self.cpos(c), chunk.ljust(self.clu, b"\0"))
            if fat: self.setfat(c, clusters[k + 1] if k + 1 < len(clusters) else 0xFFFFFFFF)
        uname = name.encode("utf-16-le")
        nlen = len(name); names = (nlen + 14) // 15
        h = 0
        for ch in name.upper().encode("utf-16-le"): h = step(h, ch)
        ts = ((2026 - 1980) << 25) | (12 << 21) | (7 << 16) | (12 << 11)
        fe = bytearray(32); fe[0] = 0x85; fe[1] = 1 + names
        struct.pack_into("<HIII", fe, 4, 0x10 if is_dir else 0x20, ts, ts, ts)
        se = bytearray(32); se[0] = 0xC0; se[1] = 1 | (0 if fat or not clusters else 2); se[3] = nlen
        struct.pack_into("<H", se, 4, h)
        struct.pack_into("<Q", se, 8, size); struct.pack_into("<I", se, 20, clusters[0] if clusters else 0); struct.pack_into("<Q", se, 24, size)
        group = [fe, se]
        for k in range(names):
            ne = bytearray(32); ne[0] = 0xC1; ne[2:2 + len(uname[30 * k:30 * k + 30])] = uname[30 * k:30 * k + 30]; group.append(ne)
        blob = bytearray(b"".join(group))
        s = 0
        for i, b in enumerate(blob):
            if i not in (2, 3): s = step(s, b)
        struct.pack_into("<H", blob, 2, s)
        # append after the last used entry of the parent
        pc = self.chain(p["first"], p["nofat"], p["size"])
        raw = self.stream(p["first"], p["nofat"], p["size"])
        end = next((i for i in range(0, len(raw), 32) if raw[i] == 0), len(raw))
        assert end + len(blob) <= len(raw), "parent directory full (tool does not grow directories)"
        for k in range(0, len(blob), 32):
            at = end + k
            self.write(self.cpos(pc[at // self.clu]) + at % self.clu, bytes(blob[k:k + 32]))

    def check(self):
        bad = []
        def walk(first, nofat, size, prefix):
            for s in self.sets(first, nofat, size):
                blob = b"".join(s["group"])
                c = 0
                for i, b in enumerate(blob):
                    if i not in (2, 3): c = step(c, b)
                h = 0
                for ch in s["name"].upper().encode("utf-16-le"): h = step(h, ch)
                if c != s["checksum"]: bad.append(f"{prefix}{s['name']}: set checksum")
                if h != s["hash"]: bad.append(f"{prefix}{s['name']}: name hash")
                if s["attr"] & 0x10: walk(s["first"], bool(s["flags"] & 2), s["size"], prefix + s["name"] + "/")
        walk(self.root, False, None, "/")
        return bad

def create(img, mb):
    subprocess.run(["truncate", "-s", f"{mb}M", img], check=True)
    subprocess.run(["sgdisk", "-n", "1:2048:0", "-t", "1:0700", img], check=True, capture_output=True)
    part = img + ".part"
    subprocess.run(["truncate", "-s", f"{mb - 2}M", part], check=True)
    subprocess.run(["mkfs.exfat", "-L", "ENOA", part], check=True, capture_output=True)
    with open(img, "r+b") as f, open(part, "rb") as p:
        f.seek(OFF); f.write(p.read())
    import os; os.remove(part)

if __name__ == "__main__":
    cmd, img = sys.argv[1], sys.argv[2]
    if cmd == "create": create(img, int(sys.argv[3])); sys.exit(0)
    v = Vol(img)
    if cmd == "put": v.add(sys.argv[3], open(sys.argv[4], "rb").read(), fat="--fat" in sys.argv)
    elif cmd == "mkdir": v.add(sys.argv[3], b"", is_dir=True, fat=True)
    elif cmd == "cat":
        r = v.lookup(sys.argv[3])
        if not r: sys.exit("not found")
        sys.stdout.buffer.write(v.stream(r["first"], r["nofat"], r["size"]))
    elif cmd == "ls":
        r = v.lookup(sys.argv[3] if len(sys.argv) > 3 else "")
        for s in v.sets(r["first"], r["nofat"], r["size"]): print(("d " if s["attr"] & 0x10 else "f ") + s["name"], s["size"])
    elif cmd == "check":
        bad = v.check()
        print("\n".join(bad) if bad else "ok"); sys.exit(1 if bad else 0)
