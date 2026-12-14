#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Offline build/verification of ENOASIG1 manifests; no runtime key generation."""
import argparse
import re
import struct
import sys
from pathlib import Path
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
from cryptography.exceptions import InvalidSignature

HEADER = struct.Struct("<8sQII")
MAGIC = b"ENOASIG1"
MAX_ENTRIES = 4096
MAX_BYTES = HEADER.size + MAX_ENTRIES * 64 + 64
MAX_LIST_BYTES = MAX_ENTRIES * 130

def bounded_read(path, limit):
    with Path(path).open("rb") as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError("input exceeds size limit")
    return data

def read_digests(path):
    raw = bounded_read(path, MAX_LIST_BYTES)
    entries = []
    for line in raw.splitlines():
        line = line.strip()
        if not line or line.startswith(b"#"):
            continue
        if not re.fullmatch(b"[0-9a-fA-F]{128}", line):
            raise ValueError("expected one SHA-512 hex digest per line")
        entries.append(bytes.fromhex(line.decode("ascii")))
        if len(entries) > MAX_ENTRIES:
            raise ValueError("too many digests")
    if not entries or len(entries) != len(set(entries)):
        raise ValueError("empty or duplicate digest list")
    return sorted(entries)

def build(entries, sequence, key):
    if not isinstance(key, Ed25519PrivateKey):
        raise ValueError("expected Ed25519 private key")
    if not 1 <= sequence <= (1 << 64) - 1:
        raise ValueError("sequence outside uint64 range")
    if not 1 <= len(entries) <= MAX_ENTRIES or any(len(e) != 64 for e in entries):
        raise ValueError("invalid digest count or size")
    entries = sorted(entries)
    if len(set(entries)) != len(entries):
        raise ValueError("duplicate digests")
    body = HEADER.pack(MAGIC, sequence, len(entries), 0) + b"".join(entries)
    return body + key.sign(body)

def verify(blob, key, floor=0):
    if not isinstance(key, Ed25519PublicKey):
        raise ValueError("expected Ed25519 public key")
    if not 0 <= floor <= (1 << 64) - 1:
        raise ValueError("minimum sequence outside uint64 range")
    if not HEADER.size + 64 <= len(blob) <= MAX_BYTES:
        raise ValueError("invalid manifest size")
    magic, sequence, count, reserved = HEADER.unpack_from(blob)
    if (magic != MAGIC or not sequence or reserved or not 1 <= count <= MAX_ENTRIES
            or len(blob) != HEADER.size + count * 64 + 64):
        raise ValueError("invalid manifest header")
    entries = [blob[i:i+64] for i in range(HEADER.size, len(blob)-64, 64)]
    if any(a >= b for a, b in zip(entries, entries[1:])):
        raise ValueError("digests not strictly ordered")
    key.verify(blob[-64:], blob[:-64])
    if sequence < floor:
        raise ValueError("sequence below minimum")
    return sequence, count

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    cmds = parser.add_subparsers(dest="cmd", required=True)
    b = cmds.add_parser("build")
    b.add_argument("--key", required=True, help="offline Ed25519 private PEM")
    b.add_argument("--sequence", required=True, type=int)
    b.add_argument("--digest-list", required=True)
    b.add_argument("--out", required=True)
    v = cmds.add_parser("verify")
    v.add_argument("--pub", required=True, help="independently trusted raw 32-byte public key")
    v.add_argument("--min-sequence", type=int, default=0)
    v.add_argument("file")
    args = parser.parse_args()
    try:
        if args.cmd == "build":
            key = serialization.load_pem_private_key(bounded_read(args.key, 16384), password=None)
            data = build(read_digests(args.digest_list), args.sequence, key)
            # Never overwrite an existing manifest or the operator's key file.
            with Path(args.out).open("xb") as out:
                out.write(data)
            print("Built ENOASIG1 sequence", args.sequence)
        else:
            pub = Ed25519PublicKey.from_public_bytes(bounded_read(args.pub, 32))
            seq, count = verify(bounded_read(args.file, MAX_BYTES), pub, args.min_sequence)
            print(f"VALID ENOASIG1 sequence={seq} entries={count}")
    except (OSError, ValueError, TypeError, InvalidSignature):
        print("ENOASIG1 operation failed: invalid input, signature, sequence or file access", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    sys.exit(main())
