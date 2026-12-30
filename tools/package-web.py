#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Build an upload-ready /enoaos/ website with real release metadata."""
import argparse, hashlib, json, pathlib, re, shutil, subprocess, sys, os
from PIL import Image
from urllib.parse import urlparse

def desktop_sources():
    """Desktop renderer sources (docs/DESKTOP_ARCHITECTURE.md), without the PC simulator."""
    return sorted(str(p) for p in pathlib.Path("desktop").rglob("*.cpp") if "sim" not in p.parts)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso",required=True)
    parser.add_argument("--update",required=True)
    parser.add_argument("--out",default="build/web-enoaos")
    parser.add_argument("--base-url",default="https://enoasoft.cz/enoaos/")
    parser.add_argument("--pub",default="keys/dev/update/public.key",help="update public key the package must verify with")
    parser.add_argument("--release",action="store_true",help="public release: refuse development keys and packages")
    args=parser.parse_args()
    base=urlparse(args.base_url)
    if base.scheme!="https" or not base.netloc or base.query or base.fragment:
        parser.error("--base-url must be an absolute HTTPS directory URL")
    package=pathlib.Path(args.update); iso=pathlib.Path(args.iso)
    if not package.is_file() or not iso.is_file(): parser.error("release files must exist")
    subprocess.run([sys.executable,"tools/enoa-update.py","verify","--pub",args.pub,str(package)],check=True)
    header=package.read_bytes()[:128]
    if header[:8]!=b"ENUPD001": parser.error("invalid update header")
    version=header[16:32].split(b"\0",1)[0].decode("ascii")
    if not re.fullmatch(r"\d+\.\d+\.\d+",version): parser.error("invalid release version")
    out=pathlib.Path(args.out).resolve()
    if pathlib.Path("build").resolve() not in out.parents:
        parser.error("output must be a subdirectory of build/")
    out.mkdir(parents=True,exist_ok=True)
    for source in pathlib.Path("web").rglob("*"):
        if source.is_file() and source.name!="README.md":
            target=out/source.relative_to("web")
            target.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(source,target)
    renderer=pathlib.Path("build/render-preview")
    subprocess.run([os.environ.get("CXX","clang++"),"-std=c++20","-O2","-Ibuild/gen",
                    "tools/render-preview.cpp",*desktop_sources(),"-o",str(renderer)],check=True)
    ppm=out/"assets/login.ppm"
    subprocess.run([str(renderer.resolve()),str(ppm)],check=True)
    with Image.open(ppm) as image: image.save(out/"assets/login.png")
    ppm.unlink()
    releases=out/"releases"; releases.mkdir(exist_ok=True)
    def artifact(source,suffix):
        name="enoaos-"+version+suffix
        target=releases/name; shutil.copyfile(source,target)
        digest=hashlib.sha256(target.read_bytes()).hexdigest()
        return dict(url="releases/"+name,size=target.stat().st_size,sha256=digest)
    image=artifact(iso,".iso"); update=artifact(package,".enu")
    development=subprocess.run([sys.executable,"tools/release-check.py","is-dev",args.pub]).returncode==0   # by content
    if args.release:
        if development: parser.error("--release: the update key is a development key (tools/release-check.py)")
        scan=subprocess.run([sys.executable,"tools/release-check.py","scan",str(iso),"--expect-update",args.pub])
        if scan.returncode: parser.error("--release: the ISO embeds a development key or not the release update key")
    release=dict(schema=1,version=version,development_key=development,iso=image,update=update)
    channel=dict(schema=1,version=version,package_url=args.base_url.rstrip("/")+"/"+update["url"],
                 size=update["size"],sha256=update["sha256"],development_key=development)
    for name,value in (("releases.json",release),("channel.json",channel)):
        (out/name).write_text(json.dumps(value,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    (out/"SHA256SUMS").write_text(image["sha256"]+"  "+image["url"]+"\n"+update["sha256"]+"  "+update["url"]+"\n",encoding="ascii")
    shutil.make_archive(str(out.parent/"enoaos-web"),"zip",out)
    print("Website ready:",out,"version",version,"development key:",development)
if __name__=="__main__": main()
