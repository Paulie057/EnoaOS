# System updates

EnoaOS updates are **signed packages** (`.enu`) applied by the `update`
command, with an automatic backup and one-step rollback. Installed systems
also find, download and verify new packages themselves over HTTPS
(see [Online channel](#online-channel)).

## For users

```text
update                          installed version, channel, policy, staged or available update
update check                    ask the online channel for a newer version
update online                   download, verify and stage it; installed at the next start
update policy off|notify|auto   background check every 24 h (default: notify)
update check /path/x.enu        verify signature and contents only
update apply /path/x.enu        back up, install, write /etc/os-release
update apply --force /path/x    allow the same or an older version
update rollback                 restore the files of the previous version
reboot                          start the new kernel
```

An update only touches system locations: `/EFI/`, `/EnoaOS/`, `/bin/`,
`/system/` and `/readme.txt`. Accounts (`/etc`), the license, `/home` and
installed bundles in `/apps` are never changed. Backups live in
`/system/backup/<previous version>/` together with a manifest of replaced and
added files.

Alternatively, booting a newer installer ISO and choosing **[a] aktualizovat**
in `install` replaces the system files in the same way.

## For EnoaSoft: building a package

```sh
make update                                     # build/enoaos-$(VERSION).enu, signed with the DEV update key
python3 tools/enoa-update.py verify --pub keys/dev/update/public.key build/enoaos-0.8.0.enu
```

Public releases go through `make release` (docs/RELEASE.md), which refuses
development keys before anything is built.

## Signing keys

Updates and licenses are trusted through **separate** Ed25519 keys:

| | build variable | development copy (public) |
|---|---|---|
| licenses | `LICENSE_PUBKEY` | `keys/dev/public.key` |
| update packages | `UPDATE_PUBKEY` (verify), `UPDATE_KEY` (sign) | `keys/dev/update/` |

The kernel verifies packages only with the compiled-in update key
(`updater::signing_key()`); a package signed with the license key is
rejected. `update` shows the key's first bytes and whether it is the
development key. Development keys are recognised by the fingerprint of the
public key (`tools/release-check.py is-dev`), not by file name.

### Systems that still trust the license key

EnoaOS up to 0.8.0 verifies packages with the license key. The first
release with a separate update key reaches those systems in one of two
ways:

1. **Bridge package** (systems with a production license key): build that
   release's `.enu` once more, signed with the production *license* private
   key, and offer it only on the channel those versions read:
   `python3 tools/enoa-update.py build --key LICENSE_PRIVATE.pem --version X.Y.Z --root build/stage --out enoaos-X.Y.Z-bridge.enu`.
   After installing it the system trusts only the update key. Later
   packages are signed with the update key alone.
2. **Reinstall or `install` → upgrade from the release ISO** (keeps user
   data). This is the required path for systems built with the
   development key: a package signed with a public key proves nothing, so
   such systems should not be moved to production trust by an update.

`make release` never signs with the license key; the bridge is a separate,
manual step on the offline signing machine.

The package contains everything in the build's system tree (`build/stage`):
bootloader, kernel, programs and bundles. `--min-version` can require a
minimum installed version for upgrades that depend on earlier ones.

## Format

```text
header   128 B  "ENUPD001" | u32 format=1 | u32 file_count | char[16] version
                | char[16] min_version | u64 payload_size | 72 B reserved
entries  128 B  char[112] absolute path | u64 size | u32 flags | u32 pad
data            file contents, in entry order
signature 64 B  Ed25519( "ENOA-UPDATE-v1" || SHA-512(header || entries || data) )
```

The kernel checks, in this order: magic and format, sizes, the signature
against the EnoaSoft public key compiled in (the same key as for licenses,
domain-separated by the `ENOA-UPDATE-v1` prefix), that every path is an
allowed system path without `..`, and the version rules. Nothing is written
before all checks pass.

## Online channel

The channel is a static JSON file, by default
`https://enoasoft.cz/enoaos/channel.json` (build with
`make UPDATE_CHANNEL_URL=...`, or override per machine in `/etc/update-channel`).
`tools/package-web.py` generates it next to the release packages:

```json
{ "schema": 1, "version": "0.7.1",
  "package_url": "https://enoasoft.cz/enoaos/releases/enoaos-0.7.1.enu",
  "size": 1796096, "sha256": "64 hex digits", "development_key": false }
```

`package_url` may also be relative to the channel (`releases/x.enu`, no `..`).
The client:

1. fetches the channel over HTTPS with certificate validation (plain HTTP and
   redirects to `http://` are refused);
2. skips channels whose `development_key` does not match the running build, so
   a development system never pulls production packages and vice versa;
3. downloads only if the version is newer than the installed one, to
   `/system/update/incoming.enu`, aborting past the announced size (max. 32 MiB);
4. checks the size and SHA-256 against the channel, then the Ed25519 signature
   and that the package version equals the channel version;
5. only then copies it to `/system/update/pending.enu`.

At the next start the pre-login updater ([LOGIN_UPDATES.md](LOGIN_UPDATES.md))
installs the pending package with the usual backup, so `update rollback` keeps
working. The hash protects against a broken download; the signature is what
makes a package trusted. A compromised web server can at most withhold updates.

The background thread `updated` checks 2 minutes after boot and then every
24 hours. With `notify` it prints a notice at login (and in `update`); with
`auto` it also downloads and stages the package. The live ISO never checks.
`make test-update-online` covers a wrong hash, a foreign signature, the
download and the installation after a reboot.

## Planned

- A/B kernel slots with automatic fallback when a new kernel fails to boot.
- Delta packages.
