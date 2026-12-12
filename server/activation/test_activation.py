#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Concurrent activation service contract using independent SQLite connections."""
import concurrent.futures
import importlib.util
from pathlib import Path
import tempfile
import threading
import time
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

path = Path(__file__).with_name("enoa_activation_server.py")
spec = importlib.util.spec_from_file_location("activation_server", path)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

with tempfile.TemporaryDirectory() as tmp:
    db = Path(tmp) / "activation.db"
    key = Ed25519PrivateKey.generate()
    now = int(time.time())
    payload = m.LICENSE.pack(b"ENL1", 1, 1, 1, now, 0, 42, b"CI fixture")
    license_text = m.b32(payload + key.sign(payload))
    stores = [m.Store(db) for _ in range(12)]
    services = [m.Service(key, s, 90) for s in stores]
    def request(i):
        return {"license": license_text, "machine": f"{i:032x}", "hostname": "ci", "version": "0.8.0"}
    barrier = threading.Barrier(len(services))
    def attempt(i):
        barrier.wait(timeout=10)
        try:
            return i, services[i].activate(request(i+1))
        except m.ApiError as e:
            assert e.code == "seats_exhausted"
            return i, None
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(services)) as pool:
        results = list(pool.map(attempt, range(len(services))))
    winners = [(i,r) for i,r in results if r is not None]
    assert len(winners) == 1, winners
    i, reply = winners[0]
    blob = m.unb32(reply["token"])
    key.public_key().verify(blob[48:], m.ACT_DOMAIN + blob[:48])
    fields = m.TOKEN.unpack(blob[:48])
    assert fields[1:5] == (42, bytes.fromhex(request(i+1)["machine"]), 1, 1)
    assert stores[0].q("SELECT COUNT(*) FROM activations")[0][0] == 1
    assert services[0].activate(request(i+1))["seats_used"] == 1
    assert services[0].deactivate(request(i+1))["released"]
    assert not services[0].deactivate(request(i+1))["released"]
    assert services[0].activate(request(99))["seats_used"] == 1
    # Failed transaction must not publish partial mutations.
    try:
        with stores[0].transaction() as conn:
            conn.execute("DELETE FROM activations")
            raise RuntimeError("synthetic transaction failure")
    except RuntimeError:
        pass
    assert stores[1].q("SELECT COUNT(*) FROM activations")[0][0] == 1
    stores[0].q("INSERT INTO revoked VALUES (?,?,?)", "000000000000002a", "fixture", now)
    try:
        services[1].activate(request(99))
        raise AssertionError("revoked license activated")
    except m.ApiError as e:
        assert e.code == "revoked"
    for s in stores:
        s.db.close()
print("PASS: concurrent seat allocation, signed token, repeat/release, transaction rollback and revocation")
