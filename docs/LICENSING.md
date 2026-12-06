# Product licensing design

> Status: **offline licensing implemented in 0.5** (keys, editions, watermark,
> wallpapers, bundles). Online activation and seat counting are planned for 0.7.
> This describes how EnoaOS *the product* is licensed to users. The license
> for the *source code* in this repository is in [LICENSE](../LICENSE).

## Editions

| | Free | Personal | Business | EnoaSoft |
|---|:---:|:---:|:---:|:---:|
| Full operating system and developer tools | ✓ | ✓ | ✓ | ✓ |
| Watermark "Activate EnoaOS" (bottom-right) | ✓ | – | – | – |
| Periodic upgrade reminder | ✓ | – | – | – |
| Custom desktop wallpaper | – | ✓ | ✓ | ✓ |
| Commercial use | – | – | ✓ | ✓ |
| Seats per license | 1 | 1 | per contract | per contract (e.g. 10) |
| Central seat management | – | – | ✓ | ✓ |
| Enoa Engine + bundled apps offered by the installer | – | – | – | ✓ |

Every installation creates local user accounts during setup; accounts are
not tied to EnoaSoft and need no internet connection. Only the license is
checked.

## License key (implemented)

```text
payload (56 bytes, little endian)
   0  "ENL1"     magic
   4  u8         version = 1
   5  u8         edition   1 Personal, 2 Business, 3 EnoaSoft
   6  u16        seats
   8  u32        issued    unix time
  12  u32        expires   unix time, 0 = never
  16  u64        license id (random)
  24  char[32]   licensee, ASCII, NUL padded
signature (64 bytes) = Ed25519(EnoaSoft private key, payload)
key = "ENOA-" + base32(payload || signature) in groups of 6
```

- The kernel (`kernel/sys/license.cpp`) decodes the key, checks the magic and
  version, verifies the signature with the public key compiled in
  (`build/gen/license_pubkey.inc`, from `LICENSE_PUBKEY`), checks the edition
  and compares `expires` with the real-time clock.
- SHA-512 and Ed25519 are implemented in `kernel/lib/ed25519.cpp` and tested
  against RFC 8032 and pyca/cryptography (`make test-crypto`).
- The key is stored in `/etc/license`. Without a valid key the edition is Free.
- `tools/enoa-license.py` creates key pairs and issues and verifies keys.

### Keys and builds

| Key | Where | Purpose |
|---|---|---|
| development pair | `keys/dev/` (public, committed) | tests, CI, anyone building from source; `license` shows `DEV KEY` |
| production private key | offline at EnoaSoft, never in git | signs customer licenses |
| production public key | given to the release build | `make LICENSE_PUBKEY=/path/public.key` |

### Where editions take effect

| Feature | Code |
|---|---|
| watermark, wallpaper lock | `kernel/sys/appearance.cpp` (`refresh_watermark`, `set_theme`) |
| EnoaSoft bundle | `bundles::install`, first-boot wizard in `kernel/shell.cpp` |
| upgrade reminder | login in `kernel/shell.cpp` |
| edition in the status bar and for programs | `statusd` in `kernel/main.cpp`, syscall `LICENSE_INFO` |

## Activation (Business and EnoaSoft editions)

Seat limits cannot be enforced offline, so multi-seat editions activate:

1. The machine sends `license_id` and a machine fingerprint (hash of stable
   hardware identifiers, no personal data) to the EnoaSoft activation server
   over TLS.
2. The server checks the seat count and returns a signed activation token
   bound to the fingerprint and valid for a period (for example 30 days).
3. The machine renews the token in the background; an expired token falls
   back to Free behaviour after a grace period.

## Free edition behaviour

- The desktop and console show a small, semi-transparent "Activate EnoaOS"
  watermark in the bottom-right corner.
- The wallpaper setting is locked to the default.
- A reminder to upgrade appears occasionally; nothing else is restricted.

## Threat model

The source is visible, so a determined user can rebuild the kernel without
checks. The goals are therefore: make honest use easy, make tampering
clearly a license violation (see section 3(d) of [LICENSE](../LICENSE)),
keep keys unforgeable (Ed25519), and enforce seats on the server side.
