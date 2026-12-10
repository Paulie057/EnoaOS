#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Signatures that EnoaBoot checks before starting the kernel or a RAM disk.

  sign   --key PRIVATE.pem --kind kernel|initrd FILE    writes FILE.sig (64 bytes)
  verify --pub PUBLIC.key  --kind kernel|initrd FILE    exit 0 if FILE.sig is valid

The signed message is  b"EnoaOS boot v1\\0" + kind + b"\\0" + SHA-512(FILE),
so a kernel signature cannot be reused for a RAM disk or for anything else
signed with the same key. Keys: keys/dev/boot (development, public on
purpose); releases use EnoaSoft's offline boot key (docs/SECURE_BOOT.md).
"""
import argparse, hashlib, sys
from pathlib import Path


def message(kind, data):
    return b"EnoaOS boot v1\0" + kind.encode() + b"\0" + hashlib.sha512(data).digest()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["sign", "verify"])
    p.add_argument("--key"); p.add_argument("--pub")
    p.add_argument("--kind", required=True, choices=["kernel", "initrd"])
    p.add_argument("file")
    a = p.parse_args()
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    data = Path(a.file).read_bytes()
    sig_path = Path(a.file + ".sig")
    if a.cmd == "sign":
        key = serialization.load_pem_private_key(Path(a.key).read_bytes(), password=None)
        sig_path.write_bytes(key.sign(message(a.kind, data)))
        return 0
    try:
        Ed25519PublicKey.from_public_bytes(Path(a.pub).read_bytes()).verify(sig_path.read_bytes(), message(a.kind, data))
    except Exception as e:  # missing file, bad signature
        print(f"{a.file}: INVALID boot signature ({e.__class__.__name__})", file=sys.stderr)
        return 1
    print(f"{a.file}: boot signature OK ({a.kind})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
