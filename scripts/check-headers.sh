#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
#
# Fails if a source file is missing the SPDX license header.
set -euo pipefail
missing=0
while IFS= read -r f; do
    if ! head -n 3 "$f" | grep -q "SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available"; then
        echo "missing header: $f"; missing=1
    fi
done < <(git ls-files '*.c' '*.cpp' '*.h' '*.asm' '*.ld' '*.py' '*.sh' 'Makefile')
if (( missing )); then echo "Add the header described in CONTRIBUTING.md"; exit 1; fi
echo "all source files have license headers"
