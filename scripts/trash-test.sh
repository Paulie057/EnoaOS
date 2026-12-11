#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Exercise actual recycle-bin operations in a disposable installed FAT image.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
scenario=$'ci\nheslo1\nheslo1\ntrash-pc\n\n{w:3}ci\nheslo1\n{w:3}{!sendkey ctrl-t}{w:1}'
scenario+=$'echo original > Desktop/keep.txt\ntrash Desktop/keep.txt\n{w:1}echo replacement > Desktop/keep.txt\nrestore keep.txt\n{w:1}cat Desktop/keep.txt\nrm Desktop/keep.txt\nrestore keep.txt\n{w:1}cat Desktop/keep.txt\n'
scenario+=$'echo discard > Desktop/drop.txt\ntrash Desktop/drop.txt\npurge drop.txt\n{w:1}mkdir Desktop/Empty\ntrash Desktop/Empty\nrestore Empty\n{w:1}echo cache > Temp/cache.txt\nrm Temp/cache.txt\n{w:1}ls Desktop\nls Trash\nls Temp\n'
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --boot-wait 20 --end-wait 3 -- "$scenario"
log="$tmp/session.serial.txt"
grep -Fq 'restore: uz existuje' "$log"
test "$(grep -Fc 'trash: ok' "$log")" -eq 3
test "$(grep -Fc 'restore: ok' "$log")" -eq 2
grep -Fq 'purge: ok' "$log"
grep -Fq 'replacement' "$log"
grep -Fq 'original' "$log"
# Inspect the actual disk after QEMU exits, independently of shell output.
mtype -i "$disk@@1M" ::/Users/ci/Desktop/keep.txt | grep -Fx original
mdir -i "$disk@@1M" ::/Users/ci/Desktop/Empty >/dev/null
for missing in Desktop/drop.txt Trash/drop.txt Trash/keep.txt Trash/Empty Temp/cache.txt; do
    if mdir -i "$disk@@1M" "::/Users/ci/$missing" >/dev/null 2>&1; then
        echo "Unexpected retained path: $missing"; exit 1
    fi
done
echo "PASS: recycle, collision-safe restore, empty folder, permanent purge and temp removal on disk"
