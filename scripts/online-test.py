#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""End-to-end test of HTTPS and online activation over the AMD PCnet NIC.

A throw-away CA signs a certificate for secure.test / license.test. The guest
gets /etc/hosts, the CA in /etc/ssl/extra-ca.pem and the activation server URL.
Two machines share a one-seat license:
  1. machine A activates online (1 of 1 seats), fetches an HTTPS page and
     rejects a certificate for the wrong host name,
  2. machine B is refused (seats exhausted) but keeps the grace period,
  3. A removes its license (seat released online), B activates.
usage: scripts/online-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import datetime, http.server, os, shutil, ssl, subprocess, sys, tempfile, threading, time
from pathlib import Path
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
now = datetime.datetime.now(datetime.timezone.utc)

def name(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
ca_key = ec.generate_private_key(ec.SECP256R1())
ca = (x509.CertificateBuilder().subject_name(name("EnoaOS CI CA")).issuer_name(name("EnoaOS CI CA"))
      .public_key(ca_key.public_key()).serial_number(x509.random_serial_number())
      .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
      .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True).sign(ca_key, hashes.SHA256()))
srv_key = ec.generate_private_key(ec.SECP256R1())
srv = (x509.CertificateBuilder().subject_name(name("secure.test")).issuer_name(ca.subject)
       .public_key(srv_key.public_key()).serial_number(x509.random_serial_number())
       .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
       .add_extension(x509.SubjectAlternativeName([x509.DNSName("secure.test"), x509.DNSName("license.test")]), critical=False)
       .sign(ca_key, hashes.SHA256()))
pem = lambda c: c.public_bytes(serialization.Encoding.PEM)
(work / "ca.pem").write_bytes(pem(ca))
(work / "chain.pem").write_bytes(pem(srv) + pem(ca))
(work / "key.pem").write_bytes(srv_key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                                     serialization.NoEncryption()))
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(work / "chain.pem", work / "key.pem")

class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = b"<h1>HTTPS test passed</h1>"
        self.send_response(200); self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def log_message(self, *a): pass
web = http.server.HTTPServer(("127.0.0.1", 0), Page)
web.socket = ctx.wrap_socket(web.socket, server_side=True)
threading.Thread(target=web.serve_forever, daemon=True).start()

act_port = 18443
act = subprocess.Popen([sys.executable, "server/activation/enoa_activation_server.py", "--db", str(work / "act.db"),
                        "serve", "--key", "keys/dev/private.pem", "--listen", f"127.0.0.1:{act_port}",
                        "--tls-cert", str(work / "chain.pem"), "--tls-key", str(work / "key.pem")],
                       stdout=subprocess.DEVNULL, stderr=open(work / "act.log", "w"))
time.sleep(1)

subprocess.run([sys.executable, "tools/enoa-license.py", "issue", "--key", "keys/dev/private.pem", "--edition", "personal",
                "--licensee", "CI one seat", "--seats", "1", "--out", str(work / "one.lic")], check=True, capture_output=True)
(work / "hosts").write_text("10.0.2.2 secure.test wrong.test license.test\n")
(work / "server").write_text(f"https://license.test:{act_port}/v1/activate\n")

def disk(name):
    d = work / name
    shutil.copyfile(DISK, d)
    i = f"{d}@@1M"
    subprocess.run(["mmd", "-i", i, "::/etc", "::/etc/ssl"], capture_output=True)
    for src, dst in [("hosts", "/etc/hosts"), ("ca.pem", "/etc/ssl/extra-ca.pem"), ("server", "/etc/activation-server"), ("one.lic", "/one.lic")]:
        subprocess.run(["mcopy", "-o", "-i", i, str(work / src), "::" + dst], check=True)
    return d

def run(out, img, script, end=4):
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / out), "--disk", str(img), "--nic", "pcnet",
                    "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", str(end), "--", script],
                   check=True, timeout=200)
    return (work / f"{out}.serial.txt").read_text(errors="replace")

def expect(log, text, what):
    if text not in log:
        print(f"  FAIL  {what}\n---- serial ----\n{log}\n---- server ----\n{(work / 'act.log').read_text()}")
        act.kill(); sys.exit(1)
    print(f"  ok    {what}")

a, b = disk("a.img"), disk("b.img")
setup = lambda host: f"ci\nheslo1\nheslo1\n{host}\n{{w:5}}/one.lic\n{{w:8}}ci\nheslo1\n{{w:4}}"
log = run("a1", a, setup("pc-a") + f"net\nlicense\nhttp https://secure.test:{web.server_port}/x\n{{w:4}}http https://wrong.test:{web.server_port}/x\n{{w:4}}")
expect(log, "AMD PCnet", "PCnet NIC detected")
expect(log, "aktivovano online (1 z 1 mist)", "machine A activated online")
expect(log, "online aktivovano (1 z 1 mist", "license status shows the activation")
expect(log, "HTTPS test passed", "HTTPS page through BearSSL")
expect(log, "certifikat nepatri tomuto serveru", "certificate for another host rejected")

log = run("b1", b, setup("pc-b") + "license\n")
expect(log, "mist licence je obsazeno", "machine B refused: seats exhausted")
expect(log, "ceka na online aktivaci - zbyva 14 dni", "machine B keeps the grace period")

log = run("a2", a, "ci\nheslo1\n{w:5}license remove\n{w:4}")
expect(log, "licence odebrana", "machine A removed its license")
log = run("b2", b, "ci\nheslo1\n{w:5}license online\n{w:4}")
expect(log, "aktivovano online (1 z 1 mist)", "machine B activated after the seat was released")

act.kill()
shutil.rmtree(work, ignore_errors=True)
print("online test passed")
