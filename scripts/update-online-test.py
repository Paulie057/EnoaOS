#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""End-to-end test of the online update channel over HTTPS.

Serves channel.json, a release catalog (docs/UPDATE_API.md) and a signed .enu
(the current system tree, version 99.0.0) from a throw-away HTTPS server the
guest trusts, then:
  1. a channel whose sha256 does not match is refused,
  2. a package signed with a foreign key is refused,
  3. a catalog with production builds only is refused by this development system,
  4. from the catalog the newest published package of the channel is picked
     (drafts, other channels, too new min_version skipped); switching the
     channel to beta finds the beta release;
  5. through the API (contract 1.9): a release without a reviewed upgrade path
     is not offered and a withdrawn installed version is reported; once the
     server confirms the path, the real package is checked, downloaded,
     staged (update online), with the
     opt-in result report switched on,
  4. after a reboot the pre-login updater installs it,
  5. the next boot reports 99.0.0 and offers update rollback.
usage: scripts/update-online-test.py DISK.img STAGE_DIR OVMF_CODE OVMF_VARS
"""
import datetime, hashlib, http.server, json, shutil, ssl, subprocess, sys, tempfile, threading
from pathlib import Path
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, ed25519

DISK, STAGE, CODE, VARS = sys.argv[1:5]
work = Path(tempfile.mkdtemp())
www = work / "www"; (www / "releases").mkdir(parents=True)
now = datetime.datetime.now(datetime.timezone.utc)

def name(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
ca_key = ec.generate_private_key(ec.SECP256R1())
ca = (x509.CertificateBuilder().subject_name(name("EnoaOS CI CA")).issuer_name(name("EnoaOS CI CA"))
      .public_key(ca_key.public_key()).serial_number(x509.random_serial_number())
      .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
      .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True).sign(ca_key, hashes.SHA256()))
key = ec.generate_private_key(ec.SECP256R1())
cert = (x509.CertificateBuilder().subject_name(name("updates.test")).issuer_name(ca.subject)
        .public_key(key.public_key()).serial_number(x509.random_serial_number())
        .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=7))
        .add_extension(x509.SubjectAlternativeName([x509.DNSName("updates.test")]), critical=False)
        .sign(ca_key, hashes.SHA256()))
pem = lambda c: c.public_bytes(serialization.Encoding.PEM)
(work / "ca.pem").write_bytes(pem(ca))
(work / "chain.pem").write_bytes(pem(cert) + pem(ca))
(work / "key.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))

def package(version, keyfile, out):
    subprocess.run([sys.executable, "tools/enoa-update.py", "build", "--key", keyfile, "--version", version,
                    "--root", STAGE, "--out", str(out)], check=True, capture_output=True)
    return out

good = package("99.0.0", "keys/dev/update/private.pem", www / "releases/enoaos-99.0.0.enu")
foreign = work / "foreign.pem"
foreign.write_bytes(ed25519.Ed25519PrivateKey.generate().private_bytes(
    serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
bad_sig = package("99.0.0", str(foreign), www / "releases/foreign.enu")

def channel(file, pkg, sha=None):
    data = pkg.read_bytes()
    (www / file).write_text(json.dumps({"schema": 1, "version": "99.0.0", "package_url": "releases/" + pkg.name,
                                        "size": len(data), "sha256": sha or hashlib.sha256(data).hexdigest(),
                                        "development_key": True}))
channel("channel.json", good)
channel("wrong-sha.json", good, sha="00" * 32)
channel("foreign.json", bad_sig)

def artifact(version, ch="dev", state="published", dev=True, pkg=good, **extra):
    data = pkg.read_bytes()
    a = {"version": version, "channel": ch, "kind": "enu", "architecture": "x86_64", "state": state,
         "size_bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
         "url": base + "/releases/" + pkg.name, "development_key": dev, "notes": "Testovaci vydani " + version}
    a.update(extra)
    return a
def catalog(file, artifacts):
    (www / file).write_text(json.dumps({"schema": 1, "automatic_install": False, "artifacts": artifacts}))

# api.enoaos.com contract 1.9 emulation: /check decides the reviewed path, /recovery the distribution state
api = {"check": None, "recovery": None, "catalog": None, "queries": []}
class Files(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k): super().__init__(*a, directory=str(www), **k)
    def log_message(self, *a): pass
    def do_GET(self):
        route = self.path.split("?")[0]
        answers = {"/api/v1/modules/updates/check": "check", "/api/v1/modules/updates/recovery": "recovery",
                   "/api/v1/modules/updates/catalog": "catalog"}
        if route not in answers: return super().do_GET()
        api["queries"].append(self.path)
        body = json.dumps(api[answers[route]]).encode()
        self.send_response(200); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(work / "chain.pem", work / "key.pem")
srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
threading.Thread(target=srv.serve_forever, daemon=True).start()
base = f"https://updates.test:{srv.server_port}"
catalog("production-only.json", [artifact("99.0.0", dev=False)])
catalog("catalog.json", [
    artifact("98.0.0"),
    artifact("99.0.0"),
    artifact("99.5.0", state="draft"),
    artifact("99.7.0", min_version="99.0.0"),
    {"version": "99.8.0", "channel": "dev", "kind": "iso", "architecture": "x86_64", "state": "published",
     "size_bytes": 1, "sha256": "ab" * 32, "url": base + "/x.iso", "development_key": True},
    artifact("100.0.0", ch="beta"),
    artifact("101.0.0", ch="stable", dev=False),
])

img = work / "disk.img"; shutil.copyfile(DISK, img)
i = f"{img}@@1M"
subprocess.run(["mmd", "-i", i, "::/etc", "::/etc/ssl"], capture_output=True)
(work / "hosts").write_text("10.0.2.2 updates.test\n")
(work / "channel").write_text(base + "/wrong-sha.json\n")
for src, dst in [("hosts", "/etc/hosts"), ("ca.pem", "/etc/ssl/extra-ca.pem"), ("channel", "/etc/update-channel")]:
    subprocess.run(["mcopy", "-o", "-i", i, str(work / src), "::" + dst], check=True)

def run(out, script, end=4, boot=14):
    subprocess.run([sys.executable, "scripts/qemu-scenario.py", str(work / out), "--disk", str(img), "--nic", "pcnet",
                    "--ovmf-code", CODE, "--ovmf-vars", VARS, "--boot-wait", str(boot), "--end-wait", str(end), "--", script],
                   check=True, timeout=240)
    return (work / f"{out}.serial.txt").read_text(errors="replace")

def expect(log, text, what):
    if text not in log:
        print(f"  FAIL  {what}\n---- serial ----\n{log}"); sys.exit(1)
    print(f"  ok    {what}")

def set_channel(url):
    (work / "channel").write_text(url + "\n")
    subprocess.run(["mcopy", "-o", "-i", i, str(work / "channel"), "::/etc/update-channel"], check=True)

log = run("u1", "ci\nheslo1\nheslo1\nci-vm\n\n{w:3}ci\nheslo1\n{w:5}update online\n{log:90:SHA-256 nesouhlasi s kanalem}")
expect(log, "SHA-256 nesouhlasi s kanalem", "package with a wrong channel hash refused")
set_channel(base + "/foreign.json")
log = run("u2", "ci\nheslo1\n{w:5}update online\n{log:90:neplatny podpis}")
expect(log, "neplatny podpis", "package signed with a foreign key refused")
set_channel(base + "/production-only.json")
log = run("u2c", "ci\nheslo1\n{w:5}update check\n{log:60:produkcni sestaveni}")
expect(log, "nabizi jen produkcni sestaveni", "catalog with production builds only refused by a development system")
def api_mode():                                    # no /etc/update-channel: the system talks to the API
    subprocess.run(["mdel", "-i", i, "::/etc/update-channel"], capture_output=True)
    (work / "api").write_text(base + "/api/v1\n")
    subprocess.run(["mcopy", "-o", "-i", i, str(work / "api"), "::/etc/update-api"], check=True)
def check_answer(reviewed, eligible, status):
    return {"schema": 1, "current_version": "0.8.0", "source_channel": "dev", "target_channel": "dev", "architecture": "x86_64",
            "latest_newer_iso_version": None, "latest_newer_enu_version": "99.0.0", "reviewed_enu_version": reviewed,
            "status": status, "signature_verified": False, "eligible_for_install": eligible, "automatic_install": False}
def recovery_answer(enu_state):
    return {"schema": 1, "version": "0.8.0", "channel": "dev", "architecture": "x86_64",
            "artifacts": {"iso": {"state": "published", "withdrawn_at": None},
                          "enu": {"state": enu_state, "withdrawn_at": 1797062920 if enu_state == "withdrawn" else None}},
            "review_recommended": enu_state == "withdrawn",
            "recovery_policy": {"location": "local", "requires_local_recovery_target": True, "remote_rollback": False, "automatic_downgrade": False},
            "automatic_install": False}
api["catalog"] = json.loads((www / "catalog.json").read_text())
set_channel(base + "/catalog.json")
log = run("u3", "ci\nheslo1\n{w:5}update channel\n{w:2}update channel beta\n{w:2}update check\n{log:60:EnoaOS 100.0.0}"
                "update channel dev\n{w:2}update check\n{log:60:EnoaOS 99.0.0}"
                "", end=3)
expect(log, "kanal dev", "development build defaults to the dev channel")
expect(log, "kanal aktualizaci: beta", "administrator switches the channel")
expect(log, "k dispozici EnoaOS 100.0.0", "beta channel offers the beta release")
expect(log, "k dispozici EnoaOS 99.0.0", "dev channel: newest published, matching release (draft, iso, min_version skipped)")
api_mode()
api["check"] = check_answer(None, False, "no_reviewed_path")
api["recovery"] = recovery_answer("withdrawn")
log = run("u3a", "ci\nheslo1\n{w:5}update check\n{log:60:schvalena cesta}{w:3}update online\n{w:15}")
expect(log, "neni schvalena cesta aktualizace", "API: a release without a reviewed upgrade path is not offered")
expect(log, "stazen z distribuce", "API: withdrawn installed version reported")
if "stazen a overen" in log: print("  FAIL  downloaded without a reviewed path"); sys.exit(1)
print("  ok    nothing downloaded without a reviewed path")
if not any("/check?version=" in q and "channel=dev" in q for q in api["queries"]):
    print("  FAIL  check did not send version and channel", api["queries"]); sys.exit(1)
print("  ok    check sends the installed version and channel")
api["check"] = check_answer("99.0.0", True, "reviewed")
api["recovery"] = recovery_answer("published")
log = run("u3b", "ci\nheslo1\n{w:5}update report on\n{w:2}update online\n{log:90:stazen a overen}{w:2}update\n{w:2}reboot\n", end=6)
expect(log, "Testovaci vydani 99.0.0", "release notes shown before download")
expect(log, "stazen a overen", "package downloaded, hash and signature verified")
expect(log, "se nainstaluje pri pristim startu", "package staged for the next start")
run("u4", "", end=25, boot=5)                       # pre-login updater installs, then reboots (QEMU exits)
log = run("u5", "ci\nheslo1\n{w:3}update\n{w:2}update report\n{w:2}update report off\n{w:2}update report\n")
expect(log, "nainstalovana verze : 99.0.0", "installed version is 99.0.0 after reboot")
expect(log, "update rollback", "rollback to the previous version is offered")
expect(log, '"version":"99.0.0"', "opt-in report queued for the confirmed update")
expect(log, '"result":"installed"', "report says installed")
if '"version":"99.0.0"' in log.split("update report off")[-1]:
    print("  FAIL  report still queued after opting out"); sys.exit(1)
print("  ok    opting out drops the queued report")

srv.shutdown()
shutil.rmtree(work, ignore_errors=True)
print("online update test passed")
