#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
"""Offline contract check: all six approved images and six real guest slots reach one request."""
import base64
import contextlib
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("design_review", root / "tools/design-review.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
names = ["aurora-approved-reference.webp", "aurora-reference-files-duplicate.webp",
         "aurora-reference-start.webp", "aurora-reference-login.webp",
         "aurora-reference-settings.webp", "aurora-reference-security.webp"]
digests = [
    "43be86db8fa387b464547e76e1274909298969ecf78348122e91a6bfdc560f6d",
    "43be86db8fa387b464547e76e1274909298969ecf78348122e91a6bfdc560f6d",
    "49d3231527bd647799a1cf1e6e5e5f8f92e1c8ac77e95cb198c1950e7d537c16",
    "0727abe7f9c39e210f8c1e188549b221903a6cd791a451e4cfdfbabb705b8071",
    "f7c296275406a6c721c08b1838ce4a2c1f47ff7e52b284935d76fab34d6aadf2",
    "6cbcf487be4134da8d06962b0585860d2084765719929e8acde2c322fb99a3e7",
]
refs = [root / "docs/images" / n for n in names]
for p, digest in zip(refs, digests):
    assert hashlib.sha256(p.read_bytes()).hexdigest() == digest, p

with tempfile.TemporaryDirectory() as tmp:
    # Valid 1x1 PNG for transport tests only (never sent to the real API).
    data = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+a0c0AAAAASUVORK5CYII=")
    actual = [Path(tmp) / (str(i) + ".png") for i in range(6)]
    for p in actual:
        p.write_bytes(data)
    args = ["design-review.py"]
    for p in refs:
        args += ["--reference", str(p)]
    for p in actual[1:]:
        args += ["--additional", str(p)]
    args += ["--", str(actual[0]), "Test only"]
    def fake_open(request, timeout):
        parts = json.loads(request.data)["contents"][0]["parts"]
        assert len(parts) == 25
        for i, p in enumerate(refs + actual):
            label, inline = parts[1+i*2:3+i*2]
            assert label["text"].endswith(p.name)
            assert label["text"].startswith("APPROVED" if i < 6 else "ACTUAL")
            assert inline["inlineData"]["mimeType"] == ("image/webp" if i < 6 else "image/png")
            assert base64.b64decode(inline["inlineData"]["data"]) == p.read_bytes()
        return io.BytesIO(b'{"candidates":[{"finishReason":"STOP","content":{"parts":[{"text":"offline OK"}]}}]}')
    out = io.StringIO()
    with patch.object(sys, "argv", args), patch.dict(os.environ, {"GEMINI_API_KEY":"offline-test","GEMINI_MODEL":"offline-test"}), patch.object(module, "urlopen", fake_open), contextlib.redirect_stdout(out):
        module.main()
    assert out.getvalue().strip() == "offline OK"
print("PASS: six exact reference images and six guest image slots in one Gemini request")
