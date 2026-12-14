# Product licensing design

> Status: **offline licensing implemented in 0.5** (keys, editions, watermark,
> wallpapers, bundles) since 0.5; online activation with seat counting since 0.7.
> This describes how EnoaOS *the product* is licensed to users. The license
> for the *source code* in this repository is in [LICENSE](../LICENSE).

## Editions

| | Free | Osobni | EnoaSoft |
|---|:---:|:---:|:---:|
| Full operating system and developer tools | ✓ | ✓ | ✓ |
| Watermark "Activate EnoaOS" (bottom-right) | ✓ | – | – |
| Periodic upgrade reminder | ✓ | – | – |
| Custom desktop wallpaper | – | ✓ | ✓ |
| Commercial use | – | – | ✓ |
| Seats per license | 1 | 1 | per contract (e.g. 10) |
| Central seat management | – | – | ✓ |
| Enoa Engine + bundled apps offered by the installer | – | – | ✓ |

Every installation creates local user accounts during setup; accounts are
not tied to EnoaSoft and need no internet connection. Only the license is
checked.

## License key (implemented)

```text
payload (56 bytes, little endian)
   0  "ENL1"     magic
   4  u8         version = 1
   5  u8         edition   1 Osobni, 2 reserved (retired), 3 EnoaSoft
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

## Online activation (implemented in 0.7)

Seat limits cannot be enforced offline, so every paid edition (Osobni and
EnoaSoft) activates online once and then renews in the background.

1. `license activate KEY` (or the first-boot wizard) stores the key and starts
   a **14-day grace period**; the edition works fully during it.
2. The kernel sends the key, a **machine fingerprint** and the host name and
   version over HTTPS to the activation server (`POST /v1/activate`). The
   fingerprint is `SHA-256("ENOA-MACHINE-v1" || /etc/machine-id || NIC MAC)`
   truncated to 16 bytes: a random ID created on first use plus the network
   card address, so a cloned VM counts as another machine. No personal data.
3. The server ([server/activation](../server/activation/README.md)) verifies the
   key, refuses revoked licenses, counts machines per license and, if a seat
   is free, returns a token:

   ```text
   payload (48 B)  "ENA1" | u64 license id | 16 B machine | u16 seats | u16 seats used
                   | u32 issued | u32 valid until | u8 edition | 7 B reserved
   signature       Ed25519( "ENOA-ACTIVATION-v1" || payload )   (EnoaSoft key)
   ```

4. The token is stored in `/etc/activation` and checked offline at every boot
   (signature, license ID, fingerprint, expiry). Tokens are valid for 90 days;
   the `activationd` kernel thread renews them when fewer than 30 days remain.
5. Without a valid token after the grace period the system falls back to Free
   (watermark, default wallpaper) and `license` says why. `license online`
   retries immediately. `license remove` releases the seat online.

The server URL is compiled in (`make ACTIVATION_URL=…`, default
`https://license.enoasoft.cz/v1/activate`) and can be overridden per machine
in `/etc/activation-server` (testing, on-premise servers).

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

## Activation integrity follow-up

The existing v1 activation service now allocates seats inside one SQLite BEGIN IMMEDIATE transaction, with revocation rechecked under the same write transaction. Repeated activation is idempotent and a signing or database failure rolls back the operation. The guest validates signed activation claims against the actual license ID, edition, seat limit, device fingerprint and time bounds before accepting a token and again at boot. Future issue time tolerates up to five minutes of clock skew. The server refuses to mint tokens for already overallocated licenses; such legacy rows require administrative cleanup. Regression tests exercise simultaneous activation across independent connections, release/retry, rollback and revocation, plus host claim constraints. This is v1 hardening, not the new account or short-code redemption service. Existing offline grace policy and v1 wire format remain. No guarantee against offline clock manipulation, local concurrent license changes, or production readiness; full guest CI pending.
