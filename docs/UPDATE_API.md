# Update & Download API (contract between EnoaOS and api.enoaos.com)

This is what EnoaOS itself reads from the release catalog at
`https://api.enoaos.com` (public contract 1.1.0,
`https://api.enoaos.com/api/v1/openapi.json`, schema `ReleaseCatalog`).
The system needs nothing beyond that schema; the fields marked *optional
extension* below make it better and can be added to the contract later.

Trust never comes from the API: every `.enu` package is verified by the
kernel with the Ed25519 update key compiled into the installed system
(docs/UPDATES.md). The catalog only says *what exists and where*; its SHA-256
and size are checked against the download, then the signature decides.

## 1. Release catalog

```
GET /api/v1/modules/updates/catalog?channel=stable&kind=enu&architecture=x86_64
Accept: application/json
```

EnoaOS sends the three query parameters; the server may ignore them and
return everything, the client filters again. HTTP/1.0 without chunked
encoding must work (the EnoaOS HTTP client is HTTP/1.0). Keep the response
under 64 KiB (at most 100 artifacts).

```json
{
  "schema": 1,
  "automatic_install": false,
  "artifacts": [
    {
      "version": "0.9.0",
      "channel": "stable",
      "kind": "enu",
      "architecture": "x86_64",
      "state": "published",
      "id": 12, "revision": 1, "published_at": 1797062920, "withdrawn_at": null,
      "size_bytes": 7340032,
      "sha256": "64 lowercase hex characters",
      "url": "https://download.enoaos.com/stable/enoaos-0.9.0.enu",
      "development_key": false,
      "min_version": "0.8.0",
      "notes": "short Czech release notes, plain text"
    }
  ]
}
```

| Field | Rules | Used by |
|---|---|---|
| `schema` | must be `1` | web, EnoaOS |
| `automatic_install` | `false`: systems with `update policy auto` only *notify*, they never download on their own. `true` lets them stage the package in the background (it is still installed only at the next start, after signature checks). | EnoaOS |
| `version` | `X.Y.Z`, digits only | web, EnoaOS |
| `channel` | `stable`, `beta` or `dev` | web, EnoaOS |
| `kind` | `enu` (update package) or `iso` (installer) | web, EnoaOS uses `enu` only |
| `architecture` | `x86_64` | web, EnoaOS |
| `state` | only `published` artifacts are offered | web, EnoaOS |
| `size_bytes` | exact file size; EnoaOS refuses packages over 32 MiB | web, EnoaOS |
| `sha256` | of the file, lowercase hex | web, EnoaOS |
| `url` | absolute `https://` URL of the file (already in contract 1.1.0). Redirects are followed (max. 3) only to `https://`. | EnoaOS, web |
| `id`, `revision`, `published_at`, `withdrawn_at` | read by the web; EnoaOS ignores them | web |
| `development_key` | *optional extension*: `true` when signed with the public development key (`keys/dev/update`). With it, a system skips packages of the wrong key type before downloading; without it, the download happens and the signature check refuses the package. | EnoaOS |
| `min_version` | *optional extension*: oldest installed version the package can update; older systems are told to reinstall from the ISO | EnoaOS |
| `notes` | optional, plain text, max. 2000 characters | web, EnoaOS app |

EnoaOS picks the highest `version` with `kind=enu`, its channel,
`architecture=x86_64`, `state=published` and (when present) a matching
`development_key`. `automatic_install` is `false` in contract 1.1.0, so
`update policy auto` behaves like `notify`: the system tells the user, the
administrator downloads with `update online`. A catalog entry is never
permission to install; the Ed25519 signature is.

`make release` writes the catalog entry for each artifact it builds
(`build/release/*.catalog.json`, section 3), so the server only has to
store it and serve the file at `url`.

## 2. Update result report (proposed endpoint, optional, off by default)

Not in contract 1.1.0 yet. Until the server has it, the requests get `404`
and the system just drops them.

Only systems where the administrator ran `update report on` send it. One
request after an update was installed and confirmed, or after the system
went back to the previous version. No device ID, user name, host name, IP
in the body or anything else.

```
POST /api/v1/modules/updates/reports
Content-Type: application/json

{"schema":1,"version":"0.9.0","previous_version":"0.8.0","channel":"stable","result":"installed"}
```

| Field | Values |
|---|---|
| `result` | `installed` (new version started and was confirmed) or `rolled_back` (it did not start and the previous version took over) |
| `version` | the version that was tried |
| `previous_version` | the version before the update |
| `channel` | `stable`, `beta`, `dev` or `custom` |

Server: answer `202` with any small body, accept at most a few requests per
IP and hour, store aggregated counts (per version and result) and drop raw
rows after 30 days (docs/CONTROL_CENTER.md, section 5). The client sends
each result once and does not retry beyond the next start.

## 3. Catalog entry written by `make release`

`build/release/enoaos-X.Y.Z.enu.catalog.json` and
`build/release/enoaos-X.Y.Z.iso.catalog.json` contain one artifact object
from section 1 with `"state": "draft"`. `url` is built from
`RELEASE_BASE_URL` (default `https://download.enoaos.com`) as
`<base>/<channel>/<file>`; `RELEASE_CHANNEL` (default `stable`) sets the
channel and `RELEASE_NOTES` the notes. Publishing = upload the file to that
URL, import the JSON and switch `state` to `published`.

## 4. Choosing a channel on EnoaOS

```
update channel                     shows channel and catalog URL
update channel stable|beta|dev     administrator only, stored in /etc/update-track
```

Default: `stable` for production builds, `dev` for builds with the
development update key. `/etc/update-channel` (a full URL) still overrides
everything, for test servers and the old `channel.json` format (schema 1
with `package_url`), which the client keeps reading.
