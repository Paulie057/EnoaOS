#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Harmless fixture only. Scan must not mutate or remove either file.
set -Eeuo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
out=$4
mkdir -p "$(dirname "$out")"
printf 'ENOA-SECURITY-TEST-v1\n' > "$tmp/match.txt"
printf 'ENOA-SECURITY-TEST-v2\n' > "$tmp/other.txt"
mcopy -i "$disk@@1M" "$tmp/match.txt" ::/match.txt
mcopy -i "$disk@@1M" "$tmp/other.txt" ::/other.txt
# Generate a throwaway signing key only on the host. The private key
# is never copied into the guest disk or published as an artifact.
python3 - "$tmp" <<'PY'
import hashlib
from pathlib import Path
import sys
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
p=Path(sys.argv[1])
key=Ed25519PrivateKey.generate()
(p/"private.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
(p/"defs.pub").write_bytes(key.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw))
(p/"foreign.pub").write_bytes(Ed25519PrivateKey.generate().public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw))
(p/"hashes.txt").write_text(hashlib.sha512((p/"other.txt").read_bytes()).hexdigest()+"\n")
PY
python3 tools/enoa-security-defs.py build --key "$tmp/private.pem" --sequence 9 --digest-list "$tmp/hashes.txt" --out "$tmp/defs.bin"
rm "$tmp/private.pem"
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
bad=bytearray((p/"defs.bin").read_bytes())
bad[-1]^=1
(p/"bad.bin").write_bytes(bad)
PY
for name in defs.pub foreign.pub defs.bin bad.bin; do
    mcopy -i "$disk@@1M" "$tmp/$name" "::/$name"
done
scenario=$'ci\nheslo1\nheslo1\nsecurity-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'console\n{w:1}security status\n{w:1}secdb status\n{w:1}secdb restore\n{w:1}secdb load /defs.bin\n{w:1}secdb stage /defs.bin\n{w:1}secscan /match.txt\n{w:2}secscan /other.txt\n{w:2}'
scenario+="{!screendump $tmp/security.ppm}{w:1}"
scenario+=$'secscan /missing.txt\n{w:1}secscan /bin\n{w:1}secdefs verify /defs.pub /defs.bin\n{w:2}secdefs scan /defs.pub /defs.bin /other.txt\n{w:2}secdefs scan /defs.pub /defs.bin /match.txt\n{w:2}secdefs verify /foreign.pub /defs.bin\n{w:2}secdefs verify /defs.pub /bad.bin\n{w:2}hello\n{w:1}security\n{w:1}security open\n{w:2}/match.txt\n{w:2}'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
cp "$tmp/session.png" "$out-center.png"
grep -Fq 'Enoa Security: opening desktop center' "$out.serial.txt"
test "$(grep -Fc 'Enoa Security: TEST_SIGNATURE_MATCH (22 bytes)' "$out.serial.txt")" -ge 2
python3 - "$tmp/security.ppm" "$out.png" <<'PY'
from PIL import Image
import sys
with Image.open(sys.argv[1]) as im:
    im.save(sys.argv[2])
PY
grep -Fq '=== Enoa Security ===' "$out.serial.txt"
test "$(grep -Fc 'secdb: DISABLED (no build-time key)' "$out.serial.txt")" -eq 4
grep -Fq 'Ochrana v realnem case: neni aktivni' "$out.serial.txt"
grep -Fq 'Enoa Security: TEST_SIGNATURE_MATCH (22 bytes)' "$out.serial.txt"
grep -Fq 'Enoa Security: NO_KNOWN_MATCH (22 bytes)' "$out.serial.txt"
grep -Fq "SHA-512: $(sha512sum "$tmp/match.txt" | cut -d' ' -f1)" "$out.serial.txt"
grep -Fq "SHA-512: $(sha512sum "$tmp/other.txt" | cut -d' ' -f1)" "$out.serial.txt"
test "$(grep -Fc 'secscan: soubor nenalezen' "$out.serial.txt")" -eq 2
grep -Fq 'Vitej v EnoaOS, security!' "$out.serial.txt"
mcopy -i "$disk@@1M" ::/match.txt "$tmp/after-match.txt"
mcopy -i "$disk@@1M" ::/other.txt "$tmp/after-other.txt"
cmp "$tmp/match.txt" "$tmp/after-match.txt"
cmp "$tmp/other.txt" "$tmp/after-other.txt"
test "$(grep -Fc 'secdefs: VERIFIED_LOCAL sequence=9 entries=1' "$out.serial.txt")" -eq 3
grep -Fq 'secdefs: DEFINITION_MATCH (22 bytes) sequence=9' "$out.serial.txt"
grep -Fq 'secdefs: TEST_SIGNATURE_MATCH (22 bytes) sequence=9' "$out.serial.txt"
test "$(grep -Fc 'secdefs: INVALID_SIGNATURE' "$out.serial.txt")" -eq 2
for name in defs.pub foreign.pub defs.bin bad.bin; do
    mcopy -i "$disk@@1M" "::/$name" "$tmp/after-$name"
    cmp "$tmp/$name" "$tmp/after-$name"
done
echo "PASS: read-only guest SHA-512 scan, signed definition diagnostics, file preservation and desktop center"
