#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""EnoaOS update package tool (.enu).

  build  --key PRIVATE.pem --version X.Y.Z --root DIR --out FILE.enu [--min-version A.B.C]
  verify --pub PUBLIC.key FILE.enu

Every file below DIR whose path starts with /EFI/, /EnoaOS/, /bin/, /system/ or
is /readme.txt is packed. The package is signed with the EnoaSoft key (the
same Ed25519 key that signs licenses; messages are domain-separated).

Format (little endian):
  header   128 B  "ENUPD001", u32 format=1, u32 file_count, char[16] version,
                  char[16] min_version, u64 payload_size, 72 B reserved
  entries  128 B each: char[112] path, u64 size, u32 flags, u32 pad
  data     file contents in entry order
  sig       64 B  Ed25519("ENOA-UPDATE-v1" || SHA-512(header || entries || data))
"""
import argparse, hashlib, os, struct, sys

try:
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    from cryptography.exceptions import InvalidSignature
except ImportError:
    sys.exit("needs the 'cryptography' package:  pip install cryptography")

HEADER = struct.Struct("<8sII16s16sQ72s")
ENTRY = struct.Struct("<112sQII")
DOMAIN = b"ENOA-UPDATE-v1"
ALLOWED = ("/EFI/", "/EnoaOS/", "/bin/", "/system/")
SKIP = {"/EnoaOS/initrd.img"}


def collect(root):
    files = []
    for dirpath, _, names in os.walk(root):
        for n in sorted(names):
            full = os.path.join(dirpath, n)
            rel = "/" + os.path.relpath(full, root).replace(os.sep, "/")
            if rel in SKIP or rel.startswith("/system/backup"):
                continue
            if rel.startswith(ALLOWED) or rel == "/readme.txt":
                files.append((rel, full))
    return sorted(files)


def cmd_build(a):
    files = collect(a.root)
    if not files:
        sys.exit("no files found under " + a.root)
    entries, data = b"", b""
    for rel, full in files:
        blob = open(full, "rb").read()
        if len(rel.encode()) >= 112:
            sys.exit("path too long: " + rel)
        entries += ENTRY.pack(rel.encode(), len(blob), 0, 0)
        data += blob
    header = HEADER.pack(b"ENUPD001", 1, len(files), a.version.encode(), (a.min_version or "").encode(),
                         len(entries) + len(data), b"")
    body = header + entries + data
    key = serialization.load_pem_private_key(open(a.key, "rb").read(), password=None)
    sig = key.sign(DOMAIN + hashlib.sha512(body).digest())
    with open(a.out, "wb") as f:
        f.write(body + sig)
    print(f"{a.out}: EnoaOS {a.version}, {len(files)} files, {len(body) + 64} bytes")


def cmd_verify(a):
    blob = open(a.file, "rb").read()
    body, sig = blob[:-64], blob[-64:]
    magic, fmt, count, ver, minv, payload, _ = HEADER.unpack(body[:128])
    if magic != b"ENUPD001" or fmt != 1 or 128 + payload != len(body):
        sys.exit("not a valid .enu package")
    pub = Ed25519PublicKey.from_public_bytes(open(a.pub, "rb").read())
    try:
        pub.verify(sig, DOMAIN + hashlib.sha512(body).digest())
    except InvalidSignature:
        sys.exit("INVALID signature")
    print(f"valid    : yes\nversion  : {ver.rstrip(b'\0').decode()}\nmin      : {minv.rstrip(b'\0').decode() or '-'}\nfiles    : {count}")
    for i in range(count):
        path, size, _, _ = ENTRY.unpack(body[128 + i * 128:256 + i * 128])
        print(f"  {size:>9}  {path.rstrip(b'\0').decode()}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("build")
    s.add_argument("--key", required=True)
    s.add_argument("--version", required=True)
    s.add_argument("--min-version")
    s.add_argument("--root", required=True)
    s.add_argument("--out", required=True)
    s.set_defaults(fn=cmd_build)
    s = sub.add_parser("verify")
    s.add_argument("--pub", required=True)
    s.add_argument("file")
    s.set_defaults(fn=cmd_verify)
    a = p.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
