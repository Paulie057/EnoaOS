#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
disk="$tmp/test.img"
truncate -s 256M "$disk"
scenario=(python3 scripts/qemu-scenario.py --ovmf-code "$2" --ovmf-vars "$3" --nic none --disk "$disk")
"${scenario[@]}" "$tmp/live" --cdrom "$1" --boot-wait 20 --end-wait 25 -- $'install\n2\n2\n1\nERASE\n'
mtype -i "$disk@@1M" ::/etc/setup.lang | grep -Fx en
mtype -i "$disk@@1M" ::/etc/keymap | grep -Fx us
"${scenario[@]}" "$tmp/session" --boot-wait 20 --end-wait 5 -- $'designer\nlocalpass\nlocalpass\n{w:2}designer\nlocalpass\n{w:2}studio web\n3\n2\nportfolio\n\n'
mtype -i "$disk@@1M" ::/Users/designer/portfolio.html > "$tmp/project"
grep -Fq '#dfa665' "$tmp/project"
grep -Fq 'Projekt 3' "$tmp/project"
