#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""EnoaOS license key tool.

  keygen  --out DIR                         create a signing key pair
  issue   --key PRIVATE.pem --edition E --licensee NAME [--seats N] [--expires YYYY-MM-DD]
          [--out FILE.lic]                  issue a signed license key
  verify  --pub PUBLIC.key KEY|FILE.lic     check a key and print its contents
  pubkey  --key PRIVATE.pem --out PUBLIC.key   extract the public key

The PRIVATE key signs licenses. Keep it offline and never commit it.
The PUBLIC key (32 raw bytes) is compiled into the kernel:
  make LICENSE_PUBKEY=/path/public.key

Key format (base32, RFC 4648, grouped as ENOA-XXXXXX-...):
  payload (56 bytes, little endian)
    0  "ENL1"            magic
    4  u8  version = 1
    5  u8  edition       1 personal, 2 business, 3 enoasoft
    6  u16 seats
    8  u32 issued        unix time
   12  u32 expires       unix time, 0 = never
   16  u64 license id    random
   24  char[32]          licensee, ASCII, NUL padded
  signature (64 bytes)   Ed25519 over the payload
"""
import argparse, base64, datetime, os, secrets, struct, sys, time

try:
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
    from cryptography.exceptions import InvalidSignature
except ImportError:
    sys.exit("needs the 'cryptography' package:  pip install cryptography")

EDITIONS = {"personal": 1, "business": 2, "enoasoft": 3}
NAMES = {v: k for k, v in EDITIONS.items()}
PAYLOAD = struct.Struct("<4sBBHIIQ32s")
assert PAYLOAD.size == 56


def encode(blob: bytes) -> str:
    b32 = base64.b32encode(blob).decode().rstrip("=")
    return "ENOA-" + "-".join(b32[i:i + 6] for i in range(0, len(b32), 6))


def decode(text: str) -> bytes:
    t = "".join(c for c in text.upper() if c.isalnum())
    if t.startswith("ENOA"):
        t = t[4:]
    t += "=" * (-len(t) % 8)
    return base64.b32decode(t)


def load_private(path):
    with open(path, "rb") as f:
        return serialization.load_pem_private_key(f.read(), password=None)


def raw_public(key) -> bytes:
    return key.public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)


def cmd_keygen(a):
    os.makedirs(a.out, exist_ok=True)
    priv_path = os.path.join(a.out, "private.pem")
    pub_path = os.path.join(a.out, "public.key")
    if os.path.exists(priv_path) and not a.force:
        sys.exit(f"{priv_path} exists (use --force to overwrite)")
    k = Ed25519PrivateKey.generate()
    pem = k.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
    fd = os.open(priv_path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(pem)
    with open(pub_path, "wb") as f:
        f.write(raw_public(k.public_key()))
    print(f"private key: {priv_path}  (keep offline, never commit)")
    print(f"public key : {pub_path}  -> make LICENSE_PUBKEY={pub_path}")


def cmd_pubkey(a):
    with open(a.out, "wb") as f:
        f.write(raw_public(load_private(a.key).public_key()))
    print(a.out)


def cmd_issue(a):
    k = load_private(a.key)
    lic = a.licensee.encode("ascii", "replace")
    if len(lic) > 31:
        sys.exit("licensee: at most 31 ASCII characters")
    expires = 0
    if a.expires and a.expires != "never":
        d = datetime.datetime.strptime(a.expires, "%Y-%m-%d").replace(tzinfo=datetime.timezone.utc)
        expires = int(d.timestamp()) + 86399
    lid = secrets.randbits(64)
    payload = PAYLOAD.pack(b"ENL1", 1, EDITIONS[a.edition], a.seats, int(time.time()), expires, lid, lic)
    key = encode(payload + k.sign(payload))
    if a.out:
        with open(a.out, "w") as f:
            f.write(key + "\n")
    print(key)
    print(f"# {a.edition}, {a.licensee}, seats {a.seats}, expires {a.expires or 'never'}, id {lid:016x}", file=sys.stderr)


def cmd_verify(a):
    text = open(a.key).read() if os.path.exists(a.key) else a.key
    blob = decode(text)
    if len(blob) != 120:
        sys.exit(f"invalid length {len(blob)}")
    payload, sig = blob[:56], blob[56:]
    pub = Ed25519PublicKey.from_public_bytes(open(a.pub, "rb").read())
    try:
        pub.verify(sig, payload)
    except InvalidSignature:
        sys.exit("INVALID signature")
    magic, ver, ed, seats, issued, exp, lid, lic = PAYLOAD.unpack(payload)
    name = lic.split(b"\0", 1)[0].decode("ascii", "replace")
    print(f"valid    : yes\nedition  : {NAMES.get(ed, ed)}\nlicensee : {name}\n"
          f"seats    : {seats}\nissued   : {datetime.datetime.fromtimestamp(issued, datetime.timezone.utc):%Y-%m-%d}\n"
          f"expires  : {'never' if not exp else datetime.datetime.fromtimestamp(exp, datetime.timezone.utc).strftime('%Y-%m-%d')}\n"
          f"id       : {lid:016x}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("keygen"); s.add_argument("--out", required=True); s.add_argument("--force", action="store_true")
    s.set_defaults(fn=cmd_keygen)
    s = sub.add_parser("pubkey"); s.add_argument("--key", required=True); s.add_argument("--out", required=True)
    s.set_defaults(fn=cmd_pubkey)
    s = sub.add_parser("issue")
    s.add_argument("--key", required=True)
    s.add_argument("--edition", required=True, choices=EDITIONS)
    s.add_argument("--licensee", required=True)
    s.add_argument("--seats", type=int, default=1)
    s.add_argument("--expires", help="YYYY-MM-DD or 'never' (default)")
    s.add_argument("--out", help="also write the key to this .lic file")
    s.set_defaults(fn=cmd_issue)
    s = sub.add_parser("verify"); s.add_argument("--pub", required=True); s.add_argument("key")
    s.set_defaults(fn=cmd_verify)
    a = p.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
