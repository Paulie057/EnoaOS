#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generates SHA-512 and Ed25519 test vectors with independent implementations
(hashlib, pyca/cryptography) for tests/crypto_test.cpp.

Line format:
  sha <msg hex> <digest hex>
  ed  <pubkey hex> <msg hex> <sig hex> <1|0 expected valid>
"""
import hashlib, os, random, sys
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives import serialization

rnd = random.Random(1234)
out = []
for n in [0, 1, 3, 55, 111, 112, 127, 128, 129, 239, 240, 1000]:
    m = bytes(rnd.getrandbits(8) for _ in range(n))
    out.append(f"sha {m.hex() or '-'} {hashlib.sha512(m).hexdigest()}")

# RFC 8032 section 7.1, test 1 and 2
out.append("ed d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a - "
           "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b 1")
out.append("ed 3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c 72 "
           "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00 1")

for i in range(300):
    k = Ed25519PrivateKey.generate()
    pk = k.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    m = os.urandom(rnd.randrange(0, 300))
    s = k.sign(m)
    case = i % 4
    if case == 0:
        out.append(f"ed {pk.hex()} {m.hex() or '-'} {s.hex()} 1")
    elif case == 1 and m:
        bad = bytearray(m); bad[rnd.randrange(len(m))] ^= 1 << rnd.randrange(8)
        out.append(f"ed {pk.hex()} {bytes(bad).hex()} {s.hex()} 0")
    elif case == 2:
        bad = bytearray(s); bad[rnd.randrange(64)] ^= 1 << rnd.randrange(8)
        out.append(f"ed {pk.hex()} {m.hex() or '-'} {bytes(bad).hex()} 0")
    else:
        other = Ed25519PrivateKey.generate().public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
        out.append(f"ed {other.hex()} {m.hex() or '-'} {s.hex()} 0")

sys.stdout.write("\n".join(out) + "\n")
