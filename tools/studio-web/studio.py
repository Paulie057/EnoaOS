#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Open a trusted local web project in Enoa Studio. Requires PHP CLI."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit, parse_qs
import webbrowser

TEXT = {".php", ".html", ".htm", ".css", ".js", ".json", ".svg", ".txt"}
LIMIT = 2 * 1024 * 1024
UI = Path(__file__).with_name("studio.html")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()
    root = args.project.resolve(strict=True)
    if not root.is_dir() or not shutil.which("php"):
        parser.error("Vyber složku projektu a nainstaluj PHP CLI (php v PATH).")
    token = secrets.token_urlsafe(32)
    lock = threading.Lock()
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    preview = f"http://127.0.0.1:{port}"

    class Editor(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def reply(self, status, data, mime="application/json"):
            self.send_response(status)
            self.send_header("Content-Type", mime)
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Referrer-Policy", "no-referrer")
            self.send_header("X-Frame-Options", "DENY")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def handle_request(self, write=False):
            url = urlsplit(self.path)
            if self.headers.get("Host") != f"127.0.0.1:{self.server.server_port}":
                return self.reply(403, b"")
            if not write and url.path == "/":
                return self.reply(200, UI.read_bytes(), "text/html; charset=utf-8")
            if self.headers.get("X-Studio-Key") != token:
                return self.reply(403, b"")
            if not write and url.path == "/project":
                files = []
                for directory, dirs, names in os.walk(root):
                    dirs[:] = [d for d in dirs if not d.startswith(".") and d not in ("node_modules", "vendor")]
                    for name in names:
                        p = Path(directory, name)
                        if not name.startswith(".") and p.suffix.lower() in TEXT and not p.is_symlink() and p.is_file():
                            files.append(p.relative_to(root).as_posix())
                payload = dict(name=root.name, preview=preview, files=sorted(files))
            elif url.path == "/file":
                try:
                    path = (root / parse_qs(url.query)["name"][0]).resolve(strict=True)
                    relative = path.relative_to(root)
                    if any(s.startswith(".") for s in relative.parts) or path.suffix.lower() not in TEXT or not path.is_file():
                        raise ValueError()
                    with lock:
                        if path.stat().st_size > LIMIT:
                            return self.reply(413, b"")
                        data = path.read_bytes()
                        if write:
                            if self.headers.get("If-Match") != hashlib.sha256(data).hexdigest():
                                return self.reply(409, b"")
                            size = int(self.headers["Content-Length"])
                            if not 0 <= size <= LIMIT:
                                return self.reply(413, b"")
                            data = self.rfile.read(size)
                            if len(data) != size:
                                raise ValueError()
                            data.decode("utf-8")
                            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                                try:
                                    tmp.write(data)
                                    tmp.close()
                                    shutil.copymode(path, tmp.name)
                                    os.replace(tmp.name, path)
                                finally:
                                    Path(tmp.name).unlink(missing_ok=True)
                        payload = dict(text=data.decode("utf-8"), revision=hashlib.sha256(data).hexdigest())
                except (KeyError, OSError, ValueError, TypeError):
                    return self.reply(400, b"")
            else:
                return self.reply(404, b"")
            self.reply(200, json.dumps(payload).encode())

        def do_GET(self):
            self.handle_request()

        def do_POST(self):
            self.handle_request(True)

    with ThreadingHTTPServer(("127.0.0.1", 0), Editor) as server:
        php = subprocess.Popen(["php", "-S", f"127.0.0.1:{port}", "-t", str(root)], cwd=root)
        try:
            for _ in range(50):
                if php.poll() is not None:
                    raise SystemExit("PHP server se nespustil.")
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=.1):
                        break
                except OSError:
                    time.sleep(.05)
            else:
                raise SystemExit("PHP server neodpovídá.")
            url = f"http://127.0.0.1:{server.server_port}/#{token}"
            print(url, flush=True)
            if not args.no_browser:
                webbrowser.open(url)
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            php.terminate()
            php.wait()


if __name__ == "__main__":
    main()
