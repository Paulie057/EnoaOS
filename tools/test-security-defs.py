#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Exercise offline tool with ephemeral signing keys and harmless hashes."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

tool = Path(__file__).with_name("enoa-security-defs.py")
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    key = Ed25519PrivateKey.generate()
    (root/"private.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    (root/"public.key").write_bytes(key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw))
    other = Ed25519PrivateKey.generate()
    (root/"foreign.key").write_bytes(other.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw))
    hashes = [hashlib.sha512(x).hexdigest() for x in (b"harmless-one", b"harmless-two")]
    (root/"digests.txt").write_text("\n".join(hashes) + "\n")
    def run(*args, ok=True):
        result = subprocess.run([sys.executable, str(tool), *args], cwd=root, capture_output=True)
        assert (result.returncode == 0) == ok, (args, result.stderr)
        return result.stdout
    args = ("build", "--key", "private.pem", "--sequence", "9", "--digest-list", "digests.txt", "--out", "defs.bin")
    run(*args)
    assert b"sequence=9 entries=2" in run("verify", "--pub", "public.key", "--min-sequence", "9", "defs.bin")
    original = (root/"defs.bin").read_bytes()
    run(*args, ok=False)
    assert (root/"defs.bin").read_bytes() == original
    run("verify", "--pub", "foreign.key", "defs.bin", ok=False)
    run("verify", "--pub", "public.key", "--min-sequence", "10", "defs.bin", ok=False)
    for offset in (0, 8, 24, len(original)-1):
        changed = bytearray(original)
        changed[offset] ^= 1
        (root/"bad.bin").write_bytes(changed)
        run("verify", "--pub", "public.key", "bad.bin", ok=False)
    (root/"bad.bin").write_bytes(original[:-1])
    run("verify", "--pub", "public.key", "bad.bin", ok=False)
    (root/"digests.txt").write_text(hashes[0]+"\n"+hashes[0]+"\n")
    run(*args[:-1], "duplicate.bin", ok=False)
    assert not (root/"duplicate.bin").exists()
    generator = tool.with_name("mk-security-key.py")
    # Distinct key succeeds, reuse of a trust anchor fails. Empty disables.
    args = [sys.executable, str(generator)]
    anchors = [str(root/"foreign.key")]*3
    assert subprocess.check_output(args+["",*anchors]).strip() == b",".join([b"0x00"]*32)
    expected = ",".join("0x%02x" % b for b in (root/"public.key").read_bytes()).encode()
    assert subprocess.check_output(args+[str(root/"public.key"),*anchors]).strip() == expected
    assert subprocess.run(args+[str(root/"foreign.key"),*anchors],capture_output=True).returncode != 0
    assert subprocess.run(args+[str(root/"defs.bin"),*anchors],capture_output=True).returncode != 0
print("PASS: offline definitions signing, verification, rollback, tampering and exclusive output")
