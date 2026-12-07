#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Network system calls end to end: ping and fetch (user programs) against
local HTTP and HTTPS servers the guest reaches through QEMU's user network.
usage: scripts/socket-test.py DISK.img OVMF_CODE OVMF_VARS
"""
import datetime, http.server, os, shutil, socket, ssl, subprocess, sys, tempfile, threading
from pathlib import Path
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

DISK, CODE, VARS = sys.argv[1:4]
work = Path(tempfile.mkdtemp())
www = work / "www"; www.mkdir()
(www / "hello.txt").write_text("Ahoj ze socketu EnoaOS\n")
big = bytes((i * 7) % 251 for i in range(300 * 1024))
(www / "big.bin").write_bytes(big)

now = datetime.datetime.now(datetime.timezone.utc)
def name(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
ca_key = ec.generate_private_key(ec.SECP256R1())
ca = (x509.CertificateBuilder().subject_name(name("EnoaOS CI CA")).issuer_name(name("EnoaOS CI CA"))
      .public_key(ca_key.public_key()).serial_number(x509.random_serial_number())
      .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
      .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True).sign(ca_key, hashes.SHA256()))
key = ec.generate_private_key(ec.SECP256R1())
cert = (x509.CertificateBuilder().subject_name(name("sockets.test")).issuer_name(ca.subject)
        .public_key(key.public_key()).serial_number(x509.random_serial_number())
        .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
        .add_extension(x509.SubjectAlternativeName([x509.DNSName("sockets.test")]), critical=False)
        .sign(ca_key, hashes.SHA256()))
pem = lambda c: c.public_bytes(serialization.Encoding.PEM)
(work / "ca.pem").write_bytes(pem(ca))
(work / "chain.pem").write_bytes(pem(cert) + pem(ca))
(work / "key.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))

class Files(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k): super().__init__(*a, directory=str(www), **k)
    def log_message(self, *a): pass
def serve(tls):
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files)
    if tls:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(work / "chain.pem", work / "key.pem")
        srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv
https, plain = serve(True), serve(False)
s = socket.socket(); s.bind(("127.0.0.1", 0)); closed_port = s.getsockname()[1]; s.close()
H, P = https.server_port, plain.server_port

img = work / "disk.img"; shutil.copyfile(DISK, img)
i = f"{img}@@1M"
subprocess.run(["mmd", "-i", i, "::/etc", "::/etc/ssl"], capture_output=True)
(work / "hosts").write_text("10.0.2.2 sockets.test wrong.test\n")
for src, dst in [("hosts", "/etc/hosts"), ("ca.pem", "/etc/ssl/extra-ca.pem")]:
    subprocess.run(["mcopy", "-o", "-i", i, str(work / src), "::" + dst], check=True)

script = ("ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:6}"
          "ping 10.0.2.2 -c 2\n{w:4}"
          "ping sockets.test -c 1\n{w:3}"
          f"fetch https://sockets.test:{H}/hello.txt\n{{w:6}}"
          f"fetch http://sockets.test:{P}/hello.txt kopie.txt\n{{w:4}}"
          "cat kopie.txt\n{w:2}"
          f"fetch https://sockets.test:{H}/big.bin big.bin\n{{w:12}}"
          f"fetch https://sockets.test:{H}/nic.txt\n{{w:5}}"
          f"fetch http://sockets.test:{closed_port}/\n{{w:4}}"
          f"fetch https://wrong.test:{H}/hello.txt\n{{w:6}}"
          "fetch https://neexistuje.invalid/\n{w:10}"
          "run ping\n{w:2}")
subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / "s"), "--disk", str(img), "--nic", "pcnet",
                "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", "14", "--end-wait", "3", "--", script],
               check=True, timeout=400)
log = (work / "s.serial.txt").read_text(errors="replace")

def expect(text, what):
    if text not in log:
        print(f"  FAIL  {what}\n---- serial ----\n{log}"); sys.exit(1)
    print(f"  ok    {what}")
expect("odpoved od 10.0.2.2: seq=2", "ping by address (ICMP echo through the raw API)")
expect("prijato 2, ztraceno 0 %", "ping statistics")
expect("PING sockets.test (10.0.2.2)", "ping resolves names through /etc/hosts")
expect("Ahoj ze socketu EnoaOS", "fetch over HTTPS prints the body")
expect("ulozeno 23 B do kopie.txt", "fetch over HTTP saves to a file")
expect(f"ulozeno {len(big)} B do big.bin", "300 KiB over HTTPS to disk")
expect("server odpovedel HTTP/1.0 404", "HTTP errors are reported")
expect("server odmitl spojeni", "closed port: connection refused")
expect("zabezpecene spojeni selhalo", "certificate for another host is rejected")
expect("neexistuje.invalid:", "unknown host fails cleanly")
expect("pouziti: ping HOST", "programs from /bin run without 'run'")
https.shutdown(); plain.shutdown()
shutil.rmtree(work, ignore_errors=True)
print("socket test passed")
