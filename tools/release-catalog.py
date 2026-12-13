#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Write the release-catalog entry for a built artifact (docs/UPDATE_API.md, section 3).

usage: tools/release-catalog.py FILE --version X.Y.Z --channel stable|beta|dev
           --base-url https://download.enoaos.com --update-pub KEY [--notes TEXT] [--min-version X.Y.Z]
Writes FILE.catalog.json next to FILE: one artifact object in the shape of the
api.enoaos.com ReleaseArtifact, with "state": "draft". The server stores it,
serves FILE at "url" and switches the state to "published".
"""
import argparse, hashlib, json, re, subprocess, sys
from pathlib import Path

VERSION = re.compile(r"^(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})$")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("--version", required=True)
    ap.add_argument("--channel", required=True, choices=["stable", "beta", "dev"])
    ap.add_argument("--base-url", required=True)
    ap.add_argument("--update-pub", required=True, help="public update key the package is verified with")
    ap.add_argument("--notes", default="")
    ap.add_argument("--min-version")
    a = ap.parse_args()

    path = Path(a.file)
    kind = {".enu": "enu", ".iso": "iso"}.get(path.suffix)
    if not kind: sys.exit(f"{path}: only .enu and .iso are catalog artifacts")
    if not VERSION.match(a.version): sys.exit(f"bad version {a.version!r}")
    if a.min_version and not VERSION.match(a.min_version): sys.exit(f"bad min version {a.min_version!r}")
    base = a.base_url.rstrip("/")
    if not base.startswith("https://"): sys.exit("--base-url must be https://")
    if len(a.notes) > 2000: sys.exit("notes are limited to 2000 characters")
    data = path.read_bytes()
    if not 0 < len(data) <= 68719476736: sys.exit("bad file size")
    if kind == "enu" and len(data) > 32 << 20: sys.exit("EnoaOS refuses .enu packages over 32 MiB")
    dev = subprocess.run([sys.executable, str(Path(__file__).with_name("release-check.py")), "is-dev", a.update_pub],
                         capture_output=True).returncode == 0
    if dev and a.channel != "dev":
        sys.exit(f"{path.name} is verified with a development key: only the dev channel may offer it")

    entry = {
        "version": a.version, "channel": a.channel, "architecture": "x86_64", "kind": kind,
        "url": f"{base}/{a.channel}/{path.name}", "sha256": hashlib.sha256(data).hexdigest(),
        "size_bytes": len(data), "notes": a.notes, "state": "draft", "development_key": dev,
    }
    if a.min_version: entry["min_version"] = a.min_version
    out = path.with_name(path.name + ".catalog.json")
    out.write_text(json.dumps(entry, indent=2, ensure_ascii=False) + "\n")
    print(f"{out}: {kind} {a.version} {a.channel} -> {entry['url']}")

if __name__ == "__main__":
    main()
