#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""EnoaOS online activation server (reference implementation).

Checks license keys, counts seats per license and issues Ed25519-signed
activation tokens bound to one machine. Python standard library +
pyca/cryptography, SQLite storage. Run it behind a TLS reverse proxy
(Caddy/nginx) in production, or give it --tls-cert/--tls-key directly.

  serve  --key PRIVATE.pem [--db activations.db] [--listen 127.0.0.1:8080] [--tls-cert C --tls-key K]
  list   [--db ...]                       all activations
  release LICENSE_ID MACHINE [--db ...]   free one seat
  revoke  LICENSE_ID [--reason TEXT]      block a license (refunds, abuse)
  unrevoke LICENSE_ID

API (JSON over HTTPS):
  POST /v1/activate    {"license": KEY, "machine": HEX32, "hostname": "...", "version": "..."}
       200 {"token": T, "edition": E, "seats": N, "seats_used": K, "valid_until": UNIX}
       4xx {"error": CODE, "message": TEXT}
  POST /v1/deactivate  {"license": KEY, "machine": HEX32}      -> 200 {"released": true|false}
  GET  /v1/health      -> 200 {"status": "ok"}
"""
import argparse, base64, http.server, json, re, socketserver, sqlite3, ssl, struct, sys, threading, time

from contextlib import contextmanager

from cryptography.hazmat.primitives import serialization
from cryptography.exceptions import InvalidSignature

LICENSE = struct.Struct("<4sBBHIIQ32s")          # 56-byte license payload (tools/enoa-license.py)
TOKEN = struct.Struct("<4sQ16sHHIIB7s")           # 48-byte activation token payload
ACT_DOMAIN = b"ENOA-ACTIVATION-v1"
EDITIONS = {1: "personal", 3: "enoasoft"}   # 2 (business) is retired
MACHINE_RE = re.compile(r"^[0-9a-f]{32}$")
assert TOKEN.size == 48


class ApiError(Exception):
    def __init__(self, status, code, message):
        super().__init__(message)
        self.status, self.code, self.message = status, code, message


def b32(data: bytes) -> str:
    return base64.b32encode(data).decode().rstrip("=")


def unb32(text: str) -> bytes:
    t = "".join(c for c in text.upper() if c.isalnum())
    if t.startswith("ENOA"):
        t = t[4:]
    return base64.b32decode(t + "=" * (-len(t) % 8))


class Store:
    def __init__(self, path):
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.lock = threading.Lock()
        self.db.executescript("""
            CREATE TABLE IF NOT EXISTS activations (
                license_id TEXT, machine TEXT, licensee TEXT, edition TEXT, hostname TEXT, version TEXT,
                first_seen INTEGER, last_seen INTEGER, PRIMARY KEY (license_id, machine));
            CREATE TABLE IF NOT EXISTS revoked (license_id TEXT PRIMARY KEY, reason TEXT, at INTEGER);
        """)

    @contextmanager
    def transaction(self):
        # Serialize the complete check-and-update operation, including
        # across processes using the same SQLite database.
        with self.lock:
            self.db.execute("BEGIN IMMEDIATE")
            try:
                yield self.db
                self.db.commit()
            except BaseException:
                self.db.rollback()
                raise

    def q(self, sql, *args):
        with self.transaction() as db:
            return db.execute(sql, args).fetchall()


class Service:
    def __init__(self, private_key, store, token_days):
        self.key = private_key
        self.pub = private_key.public_key()
        self.store = store
        self.token_days = token_days

    def check_license(self, text):
        try:
            blob = unb32(text)
        except Exception:
            raise ApiError(400, "bad_license", "Licencni klic ma neplatny format.")
        if len(blob) != 120:
            raise ApiError(400, "bad_license", "Licencni klic ma neplatnou delku.")
        payload, sig = blob[:56], blob[56:]
        try:
            self.pub.verify(sig, payload)
        except InvalidSignature:
            raise ApiError(403, "invalid_signature", "Licencni klic nevydala EnoaSoft.")
        magic, ver, ed, seats, issued, expires, lid, licensee = LICENSE.unpack(payload)
        if magic != b"ENL1" or ver != 1 or ed not in EDITIONS:
            raise ApiError(400, "bad_license", "Neznamy format licence.")
        if expires and time.time() > expires:
            raise ApiError(403, "expired", "Licence vyprsela.")
        lid_hex = f"{lid:016x}"
        if self.store.q("SELECT 1 FROM revoked WHERE license_id=?", lid_hex):
            raise ApiError(403, "revoked", "Licence byla zrusena. Kontaktujte EnoaSoft.")
        return lid, lid_hex, ed, max(seats, 1), licensee.split(b"\0", 1)[0].decode("ascii", "replace")

    @staticmethod
    def require_not_revoked(db, lid_hex):
        if db.execute("SELECT 1 FROM revoked WHERE license_id=?", (lid_hex,)).fetchone():
            raise ApiError(403, "revoked", "Licence byla zrusena. Kontaktujte EnoaSoft.")

    def activate(self, req):
        lid, lid_hex, ed, seats, licensee = self.check_license(str(req.get("license", "")))
        machine = str(req.get("machine", "")).lower()
        if not MACHINE_RE.fullmatch(machine):
            raise ApiError(400, "bad_machine", "Neplatny identifikator pocitace.")
        host = str(req.get("hostname", ""))[:64]
        version = str(req.get("version", ""))[:16]
        with self.store.transaction() as db:
            # Revocation must also be checked inside the seat transaction.
            self.require_not_revoked(db, lid_hex)
            now = int(time.time())
            known = db.execute("SELECT 1 FROM activations WHERE license_id=? AND machine=?", (lid_hex, machine)).fetchone()
            used = db.execute("SELECT COUNT(*) FROM activations WHERE license_id=?", (lid_hex,)).fetchone()[0]
            if not known and used >= seats:
                raise ApiError(409, "seats_exhausted",
                               f"Vsech {seats} mist licence je obsazeno. Uvolnete misto na jinem pocitaci (license remove) nebo rozsirte licenci.")
            # Existing overallocated databases must not mint invalid tokens.
            if used > seats:
                raise ApiError(409, "seats_exhausted", "Pocet obsazenych mist prekrocil limit licence.")
            if known:
                db.execute("UPDATE activations SET last_seen=?, hostname=?, version=? WHERE license_id=? AND machine=?",
                           (now, host, version, lid_hex, machine))
            else:
                db.execute("INSERT INTO activations VALUES (?,?,?,?,?,?,?,?)",
                           (lid_hex, machine, licensee, EDITIONS[ed], host, version, now, now))
                used += 1
            valid_until = now + self.token_days * 86400
            payload = TOKEN.pack(b"ENA1", lid, bytes.fromhex(machine), seats, used, now, valid_until, ed, b"")
            token = payload + self.key.sign(ACT_DOMAIN + payload)
        return {"token": b32(token), "edition": EDITIONS[ed], "seats": seats, "seats_used": used, "valid_until": valid_until}

    def deactivate(self, req):
        _, lid_hex, _, _, _ = self.check_license(str(req.get("license", "")))
        machine = str(req.get("machine", "")).lower()
        if not MACHINE_RE.fullmatch(machine):
            raise ApiError(400, "bad_machine", "Neplatny identifikator pocitace.")
        with self.store.transaction() as db:
            self.require_not_revoked(db, lid_hex)
            removed = db.execute("DELETE FROM activations WHERE license_id=? AND machine=?", (lid_hex, machine)).rowcount
        return {"released": bool(removed)}


def make_handler(service):
    class Handler(http.server.BaseHTTPRequestHandler):
        server_version = "EnoaActivation/1.0"
        protocol_version = "HTTP/1.0"

        def reply(self, status, obj):
            body = json.dumps(obj).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/v1/health":
                self.reply(200, {"status": "ok"})
            else:
                self.reply(404, {"error": "not_found", "message": "Neznamy endpoint."})

        def do_POST(self):
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length <= 0 or length > 4096:
                    raise ApiError(400, "bad_request", "Neplatna velikost pozadavku.")
                try:
                    req = json.loads(self.rfile.read(length))
                    assert isinstance(req, dict)
                except Exception:
                    raise ApiError(400, "bad_request", "Pozadavek neni platny JSON.")
                if self.path == "/v1/activate":
                    self.reply(200, service.activate(req))
                elif self.path == "/v1/deactivate":
                    self.reply(200, service.deactivate(req))
                else:
                    raise ApiError(404, "not_found", "Neznamy endpoint.")
            except ApiError as e:
                self.reply(e.status, {"error": e.code, "message": e.message})
            except Exception as e:  # never leak details
                sys.stderr.write(f"internal error: {e!r}\n")
                self.reply(500, {"error": "internal", "message": "Chyba serveru."})

        def log_message(self, fmt, *args):
            sys.stderr.write("%s %s\n" % (self.address_string(), fmt % args))
    return Handler


class ThreadingServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", default="activations.db")
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("serve")
    s.add_argument("--key", required=True, help="EnoaSoft Ed25519 private key (PEM)")
    s.add_argument("--listen", default="127.0.0.1:8080")
    s.add_argument("--tls-cert"); s.add_argument("--tls-key")
    s.add_argument("--token-days", type=int, default=90)
    sub.add_parser("list")
    s = sub.add_parser("release"); s.add_argument("license_id"); s.add_argument("machine")
    s = sub.add_parser("revoke"); s.add_argument("license_id"); s.add_argument("--reason", default="")
    s = sub.add_parser("unrevoke"); s.add_argument("license_id")
    a = ap.parse_args()
    store = Store(a.db)

    if a.cmd == "serve":
        key = serialization.load_pem_private_key(open(a.key, "rb").read(), password=None)
        host, port = a.listen.rsplit(":", 1)
        srv = ThreadingServer((host, int(port)), make_handler(Service(key, store, a.token_days)))
        if a.tls_cert:
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.minimum_version = ssl.TLSVersion.TLSv1_2
            ctx.load_cert_chain(a.tls_cert, a.tls_key)
            srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
        print(f"EnoaOS activation server on {'https' if a.tls_cert else 'http'}://{a.listen}", flush=True)
        srv.serve_forever()
    elif a.cmd == "list":
        for row in store.q("SELECT license_id, licensee, edition, machine, hostname, version, last_seen FROM activations ORDER BY license_id"):
            lid, who, ed, m, hostname, ver, seen = row
            print(f"{lid}  {ed:<9} {who:<24} {m}  {hostname:<16} {ver:<8} {time.strftime('%Y-%m-%d', time.gmtime(seen))}")
        for lid, reason, at in store.q("SELECT * FROM revoked"):
            print(f"REVOKED {lid} {reason}")
    elif a.cmd == "release":
        store.q("DELETE FROM activations WHERE license_id=? AND machine=?", a.license_id, a.machine.lower())
        print("released")
    elif a.cmd == "revoke":
        store.q("INSERT OR REPLACE INTO revoked VALUES (?,?,?)", a.license_id, a.reason, int(time.time()))
        print("revoked")
    elif a.cmd == "unrevoke":
        store.q("DELETE FROM revoked WHERE license_id=?", a.license_id)
        print("unrevoked")


if __name__ == "__main__":
    main()
