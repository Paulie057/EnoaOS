#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Generate the optional experimental kernel definition trust anchor."""
import sys
from pathlib import Path

def read_key(path):
    with Path(path).open("rb") as f:
        data = f.read(33)
    if len(data) != 32 or not any(data):
        raise ValueError("expected nonzero raw 32-byte public key")
    return data

def main():
    if len(sys.argv) != 5:
        return 2
    try:
        # Empty setting deliberately disables system definitions. Never use
        # the publicly known fixture or any existing license/update/boot key.
        key = read_key(sys.argv[1]) if sys.argv[1] else bytes(32)
        if sys.argv[1] and (key == bytes.fromhex("03a107bff3ce10be1d70dd18e74bc09967e4d6309ba50d5f1ddc8664125531b8")
                or any(key == read_key(p) for p in sys.argv[2:])):
            raise ValueError("definition trust anchor must be independent")
    except (OSError, ValueError):
        print("Invalid or reused Security definition public key", file=sys.stderr)
        return 1
    print(",".join("0x%02x" % b for b in key))
    return 0

if __name__ == "__main__":
    sys.exit(main())
