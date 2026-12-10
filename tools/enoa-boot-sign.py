#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Signatures that EnoaBoot checks before starting the kernel or a RAM disk.

  sign   --key PRIVATE.pem --kind kernel|initrd [--svn N] FILE   writes FILE.sig
  verify --pub PUBLIC.key  --kind kernel|initrd [--min-svn N] FILE

FILE.sig (72 bytes) = b"ESG2" + svn (uint32 LE) + Ed25519 signature of
  b"EnoaOS boot v2\\0" + kind + b"\\0" + svn (uint32 LE) + SHA-512(FILE).
The kind keeps a kernel signature from being reused for a RAM disk; the
security version (SECURITY_VERSION in the repository, raised for security
fixes) lets EnoaBoot refuse older signed kernels once a newer one started. Keys: keys/dev/boot (development, public on
purpose); releases use EnoaSoft's offline boot key (docs/SECURE_BOOT.md).
"""
import argparse, hashlib, struct, sys
from pathlib import Path


def message(kind, svn, data):
    return b"EnoaOS boot v2\0" + kind.encode() + b"\0" + struct.pack("<I", svn) + hashlib.sha512(data).digest()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["sign", "verify"])
    p.add_argument("--key"); p.add_argument("--pub")
    p.add_argument("--kind", required=True, choices=["kernel", "initrd"])
    p.add_argument("--svn", type=int, default=None, help="security version (default: SECURITY_VERSION)")
    p.add_argument("--min-svn", type=int, default=0)
    p.add_argument("file")
    a = p.parse_args()
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    data = Path(a.file).read_bytes()
    sig_path = Path(a.file + ".sig")
    if a.cmd == "sign":
        svn = a.svn if a.svn is not None else int(Path(__file__).resolve().parent.parent.joinpath("SECURITY_VERSION").read_text().split()[0])
        key = serialization.load_pem_private_key(Path(a.key).read_bytes(), password=None)
        sig_path.write_bytes(b"ESG2" + struct.pack("<I", svn) + key.sign(message(a.kind, svn, data)))
        return 0
    try:
        blob = sig_path.read_bytes()
        if len(blob) != 72 or blob[:4] != b"ESG2":
            raise ValueError("not a v2 boot signature")
        svn, = struct.unpack_from("<I", blob, 4)
        Ed25519PublicKey.from_public_bytes(Path(a.pub).read_bytes()).verify(blob[8:], message(a.kind, svn, data))
        if svn < a.min_svn:
            raise ValueError(f"security version {svn} < {a.min_svn}")
    except Exception as e:  # missing file, bad signature, old version
        print(f"{a.file}: INVALID boot signature ({e.__class__.__name__}: {e})", file=sys.stderr)
        return 1
    print(f"{a.file}: boot signature OK ({a.kind}, security version {svn})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
