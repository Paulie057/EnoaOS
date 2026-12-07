#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
"""Boot the live ISO, obtain a DHCP lease and fetch HTML through the emulated NIC."""
import http.server
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

class TestSite(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/page":
            self.send_error(404)
            return
        body=b"<h1>Enoa network transfer passed</h1>"
        self.send_response(200)
        self.send_header("Content-Type","text/html")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)

with http.server.HTTPServer(("127.0.0.1",0),TestSite) as server, tempfile.TemporaryDirectory() as work:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    out=Path(work)/"net"
    url=f"http://10.0.2.2:{server.server_port}/page"
    subprocess.run([sys.executable,"scripts/qemu-scenario.py",str(out),"--cdrom",sys.argv[1],
                    "--e1000","--boot-wait","20","--end-wait","15","--",f"net\nhttp {url}\n"],check=True,timeout=100)
    log=out.with_suffix(".serial.txt").read_text(errors="replace")
    server.shutdown()
    if "Enoa network transfer passed" not in log or "10.0.2.15" not in log:
        sys.exit(log)
    print("PASS: guest DHCP lease, ARP, TCP GET and rendered HTML from the host fixture")
