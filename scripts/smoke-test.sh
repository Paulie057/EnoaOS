#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# Headless boot test: boots a copy of the disk image in QEMU and checks that the
# kernel reaches every milestone, mounts the disk and starts the first-boot setup.
#
# usage: scripts/smoke-test.sh <image> <OVMF_CODE> <OVMF_VARS> [timeout_seconds]
set -euo pipefail

IMG=${1:?image}
OVMF_CODE=${2:?OVMF_CODE}
OVMF_VARS=${3:?OVMF_VARS}
TIMEOUT=${4:-90}

WORK=$(mktemp -d)
trap 'kill "${QPID:-}" 2>/dev/null || true; rm -rf "$WORK"' EXIT
cp "$IMG" "$WORK/disk.img"
cp "$OVMF_VARS" "$WORK/vars.fd"
LOG="$WORK/serial.log"
: > "$LOG"

qemu-system-x86_64 -machine q35 -m 256M -smp "${ENOA_SMP:-1}" -no-reboot -display none \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$WORK/vars.fd" \
    -drive format=raw,file="$WORK/disk.img" \
    -serial file:"$LOG" &
QPID=$!

EXPECT=(
    "[EnoaOS] kernel start"
    "GDT + TSS"
    "VMM: vlastni PML4"
    "Heap: kmalloc"
    "ACPI"
    "Scheduler + LAPIC timer"
    "syscall/sysret"
    "IDT funguje"
    "Disky: 1 SATA"
    "VFS: / = sata0p1"
    "prvni spusteni"
)
FAIL_PATTERNS=("KERNEL PANIC" "CHYBA")

deadline=$((SECONDS + TIMEOUT))
while (( SECONDS < deadline )); do
    for bad in "${FAIL_PATTERNS[@]}"; do
        if grep -qF "$bad" "$LOG"; then
            echo "::error::boot failed ($bad)"; cat "$LOG"; exit 1
        fi
    done
    if grep -qF "${EXPECT[-1]}" "$LOG"; then break; fi
    if ! kill -0 "$QPID" 2>/dev/null; then echo "::error::QEMU exited early"; cat "$LOG"; exit 1; fi
    sleep 1
done

status=0
for e in "${EXPECT[@]}"; do
    if grep -qF "$e" "$LOG"; then echo "  ok    $e"; else echo "  MISS  $e"; status=1; fi
done
if (( status )); then echo "---- serial log ----"; cat "$LOG"; echo "::error::smoke test failed"; exit 1; fi
echo "smoke test passed in ${SECONDS}s"
