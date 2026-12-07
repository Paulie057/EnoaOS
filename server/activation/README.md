# EnoaOS activation server

Reference implementation of the online activation service used by
`license online` / `activationd` in EnoaOS ≥ 0.7 (design:
[docs/LICENSING.md](../../docs/LICENSING.md#online-activation-implemented-in-07)).

- One Python file, standard library + `cryptography`, SQLite storage.
- Verifies license keys with the EnoaSoft public key, counts machines per
  license, refuses revoked licenses, signs 90-day activation tokens with the
  EnoaSoft **private** key (the same key that signs licenses and updates).

## Run locally

```sh
pip install cryptography
python3 server/activation/enoa_activation_server.py --db /tmp/act.db \
    serve --key keys/dev/private.pem --listen 127.0.0.1:8080
curl http://127.0.0.1:8080/v1/health
```

EnoaOS only talks HTTPS to it, so for a test VM either use `--tls-cert/--tls-key`
with a certificate the guest trusts (`/etc/ssl/extra-ca.pem`) or put it behind
a TLS proxy. Point a test machine at it with `/etc/activation-server`, e.g.
`https://license.test:8443/v1/activate`, and an `/etc/hosts` line.
`scripts/online-test.py` does exactly this in CI.

## Production deployment (license.enoasoft.cz)

The kernel's default endpoint is `https://license.enoasoft.cz/v1/activate`
(change it at build time with `make ACTIVATION_URL=…`).

1. **DNS**: `license.enoasoft.cz` → your server.
2. **Key**: copy the production `private.pem` to the server only
   (`/srv/enoa-activation/keys/private.pem`, owner root, mode 0400, mounted
   read-only). It is the most valuable secret EnoaSoft has: anyone holding it
   can issue licenses and updates. Back it up offline.
3. **Container**:

   ```sh
   docker build -t enoa-activation server/activation
   docker run -d --name enoa-activation --restart unless-stopped \
     -v /srv/enoa-activation/data:/data -v /srv/enoa-activation/keys:/keys:ro \
     -p 127.0.0.1:8080:8080 enoa-activation
   ```

4. **TLS**: terminate HTTPS with Caddy (automatic Let's Encrypt certificate,
   which EnoaOS trusts through the Mozilla root list):

   ```text
   license.enoasoft.cz {
       reverse_proxy 127.0.0.1:8080
   }
   ```

   EnoaOS speaks TLS 1.2 with ECDHE + AES-GCM / ChaCha20-Poly1305; Caddy and
   nginx defaults are compatible.
5. **Backups**: `/srv/enoa-activation/data/activations.db` (SQLite).

## Administration

```sh
D="docker exec enoa-activation python3 /app/enoa_activation_server.py --db /data/activations.db"
$D list                                   # licenses, machines, host names, last seen
$D release <license-id> <machine>         # free a seat (machine died, reinstall)
$D revoke  <license-id> --reason refund   # block a license; renewals stop, machines fall back after expiry
$D unrevoke <license-id>
```

The license ID is shown by `license` in EnoaOS and by
`tools/enoa-license.py verify`. The machine ID is shown in `list`.

## API

| Method | Path | Body | Success |
|---|---|---|---|
| POST | `/v1/activate` | `{"license", "machine", "hostname", "version"}` | `200 {"token", "edition", "seats", "seats_used", "valid_until"}` |
| POST | `/v1/deactivate` | `{"license", "machine"}` | `200 {"released": bool}` |
| GET | `/v1/health` | – | `200 {"status": "ok"}` |

Errors: `{"error": code, "message": text}` with `400 bad_license|bad_machine|bad_request`,
`403 invalid_signature|expired|revoked`, `409 seats_exhausted`. The `message`
is shown to the user in EnoaOS.

## Not included yet

Rate limiting (do it in the proxy), an admin web UI, payment integration and
automatic license e-mails.
