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
scenario=$'ci\nheslo1\nheslo1\nsecurity-pc\n\n{w:3}ci\nheslo1\n{w:4}{!sendkey ctrl-t}{w:1}'
scenario+=$'console\n{w:1}security status\n{w:1}secscan /match.txt\n{w:2}secscan /other.txt\n{w:2}'
scenario+="{!screendump $tmp/security.ppm}{w:1}"
scenario+=$'secscan /missing.txt\n{w:1}secscan /bin\n{w:1}hello\n{w:1}security status\n{w:1}security open\n{w:2}/match.txt\n{w:2}'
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
echo "PASS: read-only guest SHA-512 scan, harmless signature, file preservation and desktop center"
