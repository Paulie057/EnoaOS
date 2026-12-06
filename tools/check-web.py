#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Check static assets, IDs and generated release integrity without a browser."""
import hashlib,json,pathlib,subprocess
from html.parser import HTMLParser
class Page(HTMLParser):
    def __init__(self): super().__init__(); self.ids=set(); self.refs=[]; self.files=[]
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        if "id" in a:
            assert a["id"] not in self.ids,"duplicate id"; self.ids.add(a["id"])
        for key in ("aria-controls","aria-labelledby"):
            self.refs+=a.get(key,"").split()
        for key in ("src","href"):
            v=a.get(key,"")
            if v.startswith("assets/"): self.files.append(v)
            if v.startswith("#") and len(v)>1: self.refs.append(v[1:])
root=pathlib.Path("build/web-enoaos")
page=Page(); page.feed((root/"index.html").read_text(encoding="utf-8"))
assert all(ref in page.ids for ref in page.refs)
assert all((root/name).is_file() for name in page.files)
subprocess.run(["node","--check",str(root/"assets/site.js")],check=True)
release=json.loads((root/"releases.json").read_text())
channel=json.loads((root/"channel.json").read_text())
assert release["version"]==channel["version"] and channel["package_url"].startswith("https://enoasoft.cz/enoaos/releases/")
for kind in ("iso","update"):
    a=release[kind]; data=(root/a["url"]).read_bytes()
    assert len(data)==a["size"] and hashlib.sha256(data).hexdigest()==a["sha256"]
assert channel["sha256"]==release["update"]["sha256"]
assert "Vizuální koncept" in (root/"index.html").read_text(encoding="utf-8")
print("PASS: web assets, accessible references, JS syntax, release hashes and channel")
