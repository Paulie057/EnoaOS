# Releasing EnoaOS

Local builds and CI use the public development keys in `keys/dev` and are
marked as such (`DEV KEY` in `license`, `VYVOJOVY` in `update`,
`development_key: true` in the update channel). A public release must be
built with EnoaSoft's production keys, which never leave the offline
signing machine and are never committed or printed.

## Keys

```sh
python3 tools/enoa-license.py keygen --out ~/enoasoft-keys/license   # once
python3 tools/enoa-license.py keygen --out ~/enoasoft-keys/update    # once, a different key
```

## Building a release

```sh
make release LICENSE_PUBKEY=~/enoasoft-keys/license/public.key \
             UPDATE_PUBKEY=~/enoasoft-keys/update/public.key \
             UPDATE_KEY=~/enoasoft-keys/update/private.pem
```

`make release` first runs `tools/release-check.py preflight`, which stops
the build when:

- a key is missing,
- any key is a development key (by fingerprint, so renamed copies count),
- the update signing key does not belong to the update public key,
- one key would sign both licenses and updates.

Only then it builds the ISO and the update package, checks that the ISO
embeds the expected update and license keys and no development key
(`release-check.py scan`), verifies the package with the update key and
writes `build/release/` with `SHA256SUMS`. The checks print fingerprints of
public keys only.

## Publishing

```sh
python3 tools/package-web.py --release --pub ~/enoasoft-keys/update/public.key \
    --iso build/release/enoaos-X.Y.Z.iso --update build/release/enoaos-X.Y.Z.enu
```

`--release` refuses a development update key and an ISO that embeds a
development key. The CI website artifact is `enoaos-web-dev`: built with
development keys, for testing only.

## Checking a published ISO

```sh
python3 tools/release-check.py scan enoaos-X.Y.Z.iso
```

reports any development key compiled into the kernel on the ISO.
