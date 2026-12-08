#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Package saved Enoa Studio web assets for subsequent personal device signing."""
import argparse
import hashlib
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("project", type=Path)
parser.add_argument("ipa", type=Path)
args = parser.parse_args()
project = args.project.resolve(strict=True)
assets = {".html", ".htm", ".css", ".js", ".json", ".png", ".jpg", ".jpeg", ".gif",
          ".svg", ".webp", ".woff", ".woff2", ".ico"}
entry = next((p for p in ("index.html", "index.htm") if (project/p).is_file()), None)
if entry is None:
    parser.error("project requires index.html or index.htm")
with tempfile.TemporaryDirectory() as tmp:
    app = Path(tmp)/"Payload"/"Studio.app"
    www = app/"www"
    www.mkdir(parents=True)
    for source in project.rglob("*"):
        rel = source.relative_to(project)
        if any(part.startswith(".") for part in rel.parts):
            continue
        if source.is_symlink() or source.resolve() != source:
            parser.error(f"unsupported symbolic link: {rel}")
        if source.is_file() and source.suffix.lower() in assets:
            dest = www/rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)
    if entry != "index.html":
        shutil.copyfile(www/entry, www/"index.html")
    identifier = hashlib.sha256(project.name.encode()).hexdigest()[:16]
    info = dict(CFBundleIdentifier="cz.enoasoft.studio.p"+identifier, CFBundleExecutable="Studio",
                CFBundleName=project.name, CFBundleDisplayName=project.name, CFBundlePackageType="APPL",
                CFBundleVersion="1", CFBundleShortVersionString="1.0", MinimumOSVersion="15.0",
                CFBundleSupportedPlatforms=["iPhoneOS"], UIDeviceFamily=[1], LSRequiresIPhoneOS=True,
                UILaunchScreen={})
    (app/"Info.plist").write_bytes(plistlib.dumps(info))
    subprocess.run(["xcrun","--sdk","iphoneos","clang","-arch","arm64","-miphoneos-version-min=15.0",
                    "-fobjc-arc","-framework","UIKit","-framework","WebKit","-framework","Foundation","-framework","CoreGraphics",
                    str(Path(__file__).with_name("main.m")),"-o",str(app/"Studio")],check=True)
    subprocess.run(["xcrun","lipo","-verify_arch","arm64",str(app/"Studio")],check=True)
    args.ipa.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(args.ipa,"w",zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(app.rglob("*")):
            if path.is_file():
                archive.write(path,path.relative_to(tmp))
