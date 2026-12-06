#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# Round trip of tools/enoa-license.py with the development key: issue keys for
# every edition, verify them, and make sure a modified key is rejected.
set -euo pipefail
T=tools/enoa-license.py
PRIV=keys/dev/private.pem
PUB=keys/dev/public.key
for ed in personal business enoasoft; do
    key=$(python3 $T issue --key $PRIV --edition $ed --licensee "CI $ed" --seats 3 --expires 2099-12-31 2>/dev/null)
    python3 $T verify --pub $PUB "$key" | grep -q "edition  : $ed"
    echo "  ok    $ed"
done
key=$(python3 $T issue --key $PRIV --edition personal --licensee "CI tamper" 2>/dev/null)
bad="${key:0:30}$( [ "${key:30:1}" = "A" ] && echo B || echo A )${key:31}"
if python3 $T verify --pub $PUB "$bad" >/dev/null 2>&1; then echo "tampered key accepted"; exit 1; fi
echo "  ok    tampered key rejected"
