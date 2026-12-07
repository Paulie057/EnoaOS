#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
"""Boot the live ISO, obtain a DHCP lease and fetch HTML through the emulated NIC."""
import http.server
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

class TestSite(http.server.BaseHTTPRequestHandler):
    seen=set()

    def do_GET(self):
        if self.path not in ("/page","/browser"):
            self.send_error(404)
            return
        TestSite.seen.add(self.path)
        body=(b"<h1>Enoa network transfer passed</h1>" if self.path=="/page" else
              "<h1>První stránka přes Ethernet</h1><p>Tuto stránku poslal HTTP server do virtuálního EnoaOS.</p>".encode())
        self.send_response(200)
        self.send_header("Content-Type","text/html")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)

with http.server.HTTPServer(("127.0.0.1",0),TestSite) as server, tempfile.TemporaryDirectory() as work:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    origin=f"http://10.0.2.2:{server.server_port}"
    for model in ("e1000","e1000e","pcnet"):  # Intel PRO/1000, Intel 82574L (I219 family), AMD PCnet (VirtualBox default)
        TestSite.seen.clear()
        out=Path(work)/f"net-{model}"
        subprocess.run([sys.executable,"scripts/qemu-scenario.py",str(out),"--cdrom",sys.argv[1],
                        "--nic",model,"--boot-wait","20","--end-wait","15","--",f"http {origin}/page\n{{w:2}}net\n{{w:1}}web {origin}/browser\n"],check=True,timeout=100)
        log=out.with_suffix(".serial.txt").read_text(errors="replace")
        if "Enoa network transfer passed" not in log or "10.0.2.15" not in log or "/browser" not in TestSite.seen:
            sys.exit(f"[{model}]\n"+log)
        print(f"  ok    {model}: DHCP lease, ARP, TCP GET, rendered HTML")
        if model=="e1000": shutil.copyfile(out.with_suffix(".png"),"build/enoa-web-qemu.png")
    server.shutdown()
    print("PASS: guest DHCP lease, ARP, TCP GET and rendered HTML from the host fixture (e1000, e1000e, PCnet)")
