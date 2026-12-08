#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Release key checks for EnoaOS.

  is-dev KEY                      exit 0 if KEY (32-byte public key or PEM private key)
                                  is one of the public development keys
  preflight --license-pub P --update-pub P --update-key PEM
                                  refuse a release built with development keys,
                                  a mismatched update key pair or one key for both jobs
  scan FILE [--expect-update P] [--expect-license P]
                                  report which known keys a kernel or ISO embeds;
                                  fails on development keys or a missing expected key
  fingerprint KEY                 SHA-256 of the raw public key

Keys are recognised by content (fingerprint of the raw Ed25519 public key),
so renaming or copying a development key does not hide it. Nothing secret
is printed: only fingerprints of public keys.
"""
import argparse, hashlib, sys
from pathlib import Path

# SHA-256 of the raw 32-byte public keys in keys/dev (public on purpose).
DEV_KEYS = {
    "538feb06c83a54ec5d0fffc2f5d943443c0694681f676399b4334a81ee18e5d4": "development license key (keys/dev/public.key)",
    "62fe3f97dd6467eb9d62d363da45286fa080cc29c369bd1ebd31cc519b13fb8d": "development update key (keys/dev/update/public.key)",
}


def raw_public(path):
    """32-byte public key from a raw public key file or a PEM private key."""
    data = Path(path).read_bytes()
    if len(data) == 32:
        return data
    if b"PRIVATE KEY" in data:
        from cryptography.hazmat.primitives import serialization
        key = serialization.load_pem_private_key(data, password=None)
        return key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    raise SystemExit(f"{path}: not a 32-byte Ed25519 public key or a PEM private key")


def fp(raw):
    return hashlib.sha256(raw).hexdigest()


def dev_keys_from_repo():
    """Raw development public keys, also when the repo copies are renamed."""
    keys = {}
    for p in Path(__file__).resolve().parent.parent.joinpath("keys/dev").rglob("public.key"):
        raw = p.read_bytes()
        if fp(raw) in DEV_KEYS:
            keys[fp(raw)] = raw
    return keys


def cmd_is_dev(a):
    try:
        return 0 if fp(raw_public(a.key)) in DEV_KEYS else 1
    except (OSError, SystemExit, ValueError):
        return 2


def cmd_fingerprint(a):
    print(fp(raw_public(a.key)))
    return 0


def cmd_preflight(a):
    problems = []
    keys = {}
    for name, path in (("license public key", a.license_pub), ("update public key", a.update_pub), ("update signing key", a.update_key)):
        if not path or not Path(path).is_file():
            problems.append(f"{name} missing ({path or 'not set'})")
            continue
        try:
            keys[name] = raw_public(path)
        except (SystemExit, ValueError) as e:
            problems.append(f"{name}: {e}")
    for name, raw in keys.items():
        if fp(raw) in DEV_KEYS:
            problems.append(f"{name} is the {DEV_KEYS[fp(raw)]}")
    if "update public key" in keys and "update signing key" in keys and keys["update public key"] != keys["update signing key"]:
        problems.append("update signing key does not belong to the update public key")
    if "license public key" in keys and "update public key" in keys and keys["license public key"] == keys["update public key"]:
        problems.append("the same key signs licenses and updates; use a separate update key")
    for name, raw in keys.items():
        print(f"  {name:20s} {fp(raw)}")
    if problems:
        for p in problems:
            print(f"RELEASE REFUSED: {p}", file=sys.stderr)
        return 1
    print("release keys OK: production keys, separate for licenses and updates")
    return 0


def cmd_scan(a):
    blob = Path(a.file).read_bytes()
    bad = 0
    for f, raw in dev_keys_from_repo().items():
        if raw in blob:
            print(f"  contains {DEV_KEYS[f]}  {f}")
            bad = 1
    for label, path in (("update", a.expect_update), ("license", a.expect_license)):
        if path:
            raw = raw_public(path)
            found = raw in blob
            print(f"  {'contains' if found else 'MISSING '} expected {label} key  {fp(raw)}")
            if not found:
                bad = 1
    if not bad:
        print(f"{a.file}: no development keys")
    return bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    x = s.add_parser("is-dev"); x.add_argument("key"); x.set_defaults(fn=cmd_is_dev)
    x = s.add_parser("fingerprint"); x.add_argument("key"); x.set_defaults(fn=cmd_fingerprint)
    x = s.add_parser("preflight")
    x.add_argument("--license-pub"); x.add_argument("--update-pub"); x.add_argument("--update-key")
    x.set_defaults(fn=cmd_preflight)
    x = s.add_parser("scan"); x.add_argument("file"); x.add_argument("--expect-update"); x.add_argument("--expect-license")
    x.set_defaults(fn=cmd_scan)
    a = p.parse_args()
    sys.exit(a.fn(a))


if __name__ == "__main__":
    main()
