# Production license verification key

`license-public.key` is EnoaSoft's 32-byte raw Ed25519 **public** key for
licenses issued by Admin from 2026-12-19. Its SHA-256 fingerprint is:

```
0288e2df57be021b40177f9d152b7557300c464686f22adc1061275ff25f9752
```

The private key stays in the dedicated production signing service on
`enoa-test01`. It is never part of this repository, a build or a license file.
License signing is separate from update, boot and Secure Boot signing.

Build an ISO that accepts these licenses in a separate build directory:

```sh
make iso BUILD=build-production \
  LICENSE_PUBKEY=keys/release/license-public.key \
  ACTIVATION_URL=https://license.enoaos.com/v1/activate
```

This changes license verification and activation only. It does not replace
the other production signing keys required by `make release`; see
`docs/RELEASE.md`. The default developer build still uses `keys/dev/public.key`.
Previously built images need rebuilding with this key before they can accept
the new production licenses. Use a separate build directory to avoid mixing
objects compiled with different keys or activation URLs.

The activation endpoint uses the same PostgreSQL license and seat records
as Admin and supports the existing `/v1/activate`, `/v1/deactivate` and
`/v1/health` protocol. Tokens last 90 days; Osobní has one seat and EnoaSoft
uses the number of seats agreed at issuance.

Check the exported key before a release:

```sh
python3 tools/release-check.py fingerprint keys/release/license-public.key
```
