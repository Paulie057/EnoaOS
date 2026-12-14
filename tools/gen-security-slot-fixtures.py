#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generate independent ephemeral signatures for QEMU definition slot tests."""
import hashlib
from pathlib import Path
import struct
import sys
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

root = Path(sys.argv[1])
root.mkdir(parents=True, exist_ok=False)
key = Ed25519PrivateKey.generate()
(root / "defs.pub").write_bytes(key.public_key().public_bytes(
    serialization.Encoding.Raw, serialization.PublicFormat.Raw))
probe = b"ENOA-SECURITY-TEST-v2\n"
other = b"ENOA-SECURITY-TEST-v3\n"
(root / "probe.txt").write_bytes(probe)
def manifest(sequence, payload, signer):
    body = struct.pack("<8sQII", b"ENOASIG1", sequence, 1, 0) + hashlib.sha512(payload).digest()
    return body + signer.sign(body)
for sequence, payload in ((9, probe), (10, other), (11, probe)):
    (root / f"defs{sequence}.bin").write_bytes(manifest(sequence, payload, key))
(root / "foreign.bin").write_bytes(manifest(99, probe, Ed25519PrivateKey.generate()))
bad = bytearray(manifest(12, probe, key))
bad[-1] ^= 1
(root / "bad.bin").write_bytes(bad)
# Private keys are only in process memory, never serialized or published.
