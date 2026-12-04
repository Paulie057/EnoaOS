# Product licensing design

> Status: **design**. Nothing in this document is implemented yet (planned for 0.5 and 0.7).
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

## License key

A license is a small signed document, encoded as Base32 for typing and as a
file (`/etc/license`) for copying:

```text
payload  = version | edition | licensee | seats | issued | expires | license_id
signature = Ed25519(EnoaSoft private key, payload)
key      = base32(payload || signature), grouped as XXXXX-XXXXX-…
```

- The EnoaSoft **public** key is compiled into the kernel. The private key
  stays offline at EnoaSoft and is never committed to this repository.
- Verification is fully offline, so a Personal license works on a machine
  that never goes online.
- Tampering with any field invalidates the signature.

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
