#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
# Vendor installer inspection only; do not execute external binaries on the host.
set -Eeuo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/disk.img"
cp --reflink=auto "$1" "$disk"
out=$4
mkdir -p "$(dirname "$out")"
report="$out.report.txt"
: > "$report"
scenario=$'ci\nheslo1\nheslo1\nperf-pc\n\n{w:3}ci\nheslo1\n{w:5}{!sendkey ctrl-t}{w:1}perf 5\n{w:7}perf 5\n{w:7}'
steam=false
# Valve's CDN; no credentials, no redistribution and no host execution.
if curl --fail --location --proto '=https' --proto-redir '=https' \
    --connect-timeout 10 --max-time 60 --max-filesize 16777216 \
    -o "$tmp/SteamSetup.exe" \
    https://cdn.cloudflare.steamstatic.com/client/installer/SteamSetup.exe &&
    test "$(wc -c < "$tmp/SteamSetup.exe")" -le 16777216 &&
    test "$(head -c 2 "$tmp/SteamSetup.exe")" = MZ; then
    sha256sum "$tmp/SteamSetup.exe" | sed 's|  .*|  SteamSetup.exe|' >> "$report"
    wc -c < "$tmp/SteamSetup.exe" | awk '{print "Steam installer bytes:",$1}' >> "$report"
    mcopy -i "$disk@@1M" "$tmp/SteamSetup.exe" ::/SteamSetup.exe
    steam=true
    scenario+=$'exeinfo /SteamSetup.exe\n{w:4}peimports /SteamSetup.exe\n{w:6}appinstall steam-probe /SteamSetup.exe\n{w:2}run /SteamSetup.exe\n{w:2}apps\n{w:2}'
else
    echo "Steam probe: vendor download unavailable or not a bounded MZ file." >> "$report"
fi
python3 scripts/qemu-scenario.py "$tmp/session" --disk "$disk" \
    --ovmf-code "$2" --ovmf-vars "$3" --nic none --smp 2 --mem 512 \
    --boot-wait 20 --end-wait 3 -- "$scenario"
cp "$tmp/session.serial.txt" "$out.serial.txt"
python3 - "$out.serial.txt" "$report" <<'PY'
import re, sys, pathlib
log=pathlib.Path(sys.argv[1]).read_text(errors="replace")
pattern=r"PERF ms=(\d+) cpu_samples=(\d+) busy_samples=(\d+) cpu_permille=(\d+) ram_start_kib=(\d+) ram_used_kib=(\d+) ram_total_kib=(\d+) switches=(\d+)"
samples=[list(map(int,m.groups())) for m in re.finditer(pattern,log)]
assert len(samples)==2, f"expected two performance samples, got {len(samples)}"
with open(sys.argv[2],"a") as f:
    f.write("Guest: QEMU, 2 vCPU, 512 MiB configured, idle logged-in terminal, no NIC/audio device.\n")
    for ms,total,busy,pct,rs,ru,rt,sw in samples:
        assert ms>=4900 and total>0 and 0<=busy<=total and 0<=pct<=1000 and ru<=rt
        assert pct==busy*1000//total
        f.write(f"{ms} ms: CPU {pct/10:.1f}% (sampled), RAM {ru/1024:.2f} MiB used of {rt/1024:.2f} usable, switches {sw}\n")
PY
if "$steam"; then
    grep -Fq 'appinstall steam-probe: neplatny argument' "$out.serial.txt"
    grep -Fq 'neplatna ELF signatura' "$out.serial.txt"
    if mdir -i "$disk@@1M" "::/Program Files/steam-probe" >/dev/null 2>&1 ||
       mdir -i "$disk@@1M" "::/Program Files (x86)/steam-probe" >/dev/null 2>&1; then
        echo "Unexpected PE package installed"; exit 1
    fi
    grep -E 'Windows PE|Import DLL:|PE imports:|Import:|EWCL imports:|peimports:|exeinfo:|appinstall steam-probe:|neplatna ELF signatura' "$out.serial.txt" >> "$report" || true
    echo "Steam installation/launch blocked by native ELF-only runtime (expected); no Steam client executed." >> "$report"
fi
cat "$report"
