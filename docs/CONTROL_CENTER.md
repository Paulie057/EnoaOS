# EnoaOS Control Center — návrh integračního kontraktu

Status: návrh pro oddělený privátní repozitář `enoaos-control-center`. Nic z tohoto dokumentu není nasazená služba. Enoa Security definition work is paused; existing experiments and their CI remain intact. This change adds only a freestanding product-code syntax helper and host tests, not network requests or account changes.

## 1. Topologie

- Interní webová administrace: navrhovaná `admin.enoaos.cz`.
- Samoobsluha uživatele: navrhovaná `account.enoaos.cz`.
- API klienta: navrhovaná `api.enoaos.cz`.
- Stávající `license.enoasoft.cz/v1/activate` zůstává kompatibilní. Referenční Python/SQLite server je v [server/activation](../server/activation/README.md); není důkazem produkčního nasazení.
- Samostatný identity provider (OIDC), oddělená interní správa s MFA, backend, PostgreSQL, oddělený podpisový servis, reverzní proxy HTTPS. Jeden modulární backend pro MVP; nativní desktopová administrace může později použít stejné API. Výběr frameworku není závazný.
- Interní admin UI nikdy neobdrží signing private keys, hesla, hashe hesel ani dlouhodobé obnovovací tokeny uživatelů.

## 2. Krátký produktový kód

Canonical form: 16 symbols from `0123456789ABCDEFGHJKMNPQRSTVWXYZ`. Display as XXXX-XXXX-XXXX-XXXX, 19 ASCII characters including separators. Cryptographically secure uniform random generation provides 80 bits. Accept lowercase or compact spelling, reject all other characters. `common/product_code.h` validates syntax only; it is not called by current activation code. Example placeholders are not issued licenses.

- Backend generates using OS CSPRNG; uniqueness constraint and retry. Never derive from account, date, hardware or sequence.
- Store only keyed HMAC-SHA-256 of canonical code (secret separate from DB), last four display symbols, issue ID, edition, seat limit, expiry, status. Full code is shown/delivered only at issuance, not in logs, URLs, telemetry or later admin list. Rotate lookup secret with explicit version/migration policy.
- Redeem over authenticated TLS POST, enforce account/seat authorization, rate limits and generic invalid-code errors; one-time account claim, then account-based reactivation. Transactionally handle concurrent claims/seats and idempotent retries.
- Short code is an online redemption credential, NOT an offline signature. Server returns existing Ed25519 signed ENL1 license + matching ENA1 activation token in documented encoding; kernel independently checks signatures, identity, edition, expiry and device binding before saving. Existing long signed license files remain supported for offline or migration scenarios.
- Do not use the code itself as a new license-signing key or skip current verification. Separate license/activation signer from OS update, boot and Security definition keys. Audit current implementation and documentation for key reuse before production; do not copy private keys into the web application. No production key generated here.

## 3. Účty a přihlašování

Online account is optional during setup and is the preferred identity for connected use. Provide Create account / Sign in / Offline setup; do not force connection or strand existing users on service outage. At first registration choose a username, email and authentication method. Email verification and recovery live in an identity service, not in the admin application. If passwords are offered, the identity service stores only an appropriate salted password verifier (e.g. Argon2id), never plaintext; if no server-side password verifiers are acceptable, use passkeys or external identity instead. Admin personnel cannot read a password or its verifier. No password forwarding through general API, diagnostic, device or license records.

Start with browser/device pairing on a trusted HTTPS account page (QR/short-lived user code, explicit confirmation, bounded polling and expiry); native setup registration needs a vetted TLS/authentication implementation. Bind the returned account identifier to a local profile. Keep a local offline unlock credential or equivalent device-bound credential, distinct from the online password. Existing local accounts are not deleted or forcibly converted. Central account suspension affects online services/entitlements, never remotely wipes or makes personal files inaccessible. Recovery, sign-out, account unlink and device replacement require explicit user action.

Account admin record: opaque account ID, display username, account status, timestamps; verified email is held by the identity service, visible only to authorized support if needed. No password material in Control Center.

## 4. Device identity

Current v1 fingerprint is SHA-256 over an install ID and NIC MAC, truncated to 16 bytes, with hostname and version sent at activation ([LICENSING.md](LICENSING.md)). Do not silently change that format or break existing seats. Hostnames and stable fingerprints can identify people; treat them accordingly.

Proposed v2: per-installation random 128-bit identifier (CSPRNG), registered with an authenticated account and an installation key where supported. Server stores a scoped pseudonymous device ID or HMAC, associated license/account ID, OS version, architecture and last activation. Never upload raw serial numbers, MAC addresses, disk IDs or motherboard identifiers by default. A reinstall may change ID; hardware replacement and lost devices use authenticated seat release/rebind. This is a device registration ID, not a tamper-proof hardware attestation. TPM binding is a later optional feature. Device inventory for diagnostics is separately permissioned.

## 5. Data collection — explicit scope, no blanket cache upload

Separate activation/security operations from optional diagnostics. Activation sends only information required to manage a seat; diagnostic upload is opt-in and off by default, with a clear setup/settings choice, local preview, revocation and no penalty to paid features. No covert collection.

| Dataset | Allowed data | Proposed retention |
|---|---|---|
| Account/device/license | IDs, username, edition, seats, expiry, version, last activation | While necessary for account/license operation; deletion policy to define |
| Operational API logs | request ID, route, status, duration, coarse error; no bodies, credentials or codes | 30 days |
| Opt-in metrics | version/build, boot result/time, driver class or aggregate counts, bounded CPU/RAM aggregates | 30 days raw; aggregated anonymized reporting if validated |
| User-approved crash reports | sanitized error code, component, bounded stack addresses/module offsets, selected reviewed log excerpt | 30 days |
| Client cache | local capped queue of allowlisted events; retry with backoff; purge on opt-out | 7 days maximum, proposed |
| Admin audit | actor ID, action, target opaque ID, outcome, timestamp, reason | 180 days proposed, separate access |

Never ingest browser caches, browsing history, keystrokes, clipboard, document contents, user file paths, passwords, tokens, license codes or memory dumps by default. Use allowlisted structured fields and server-side validation/redaction; do not assume arbitrary text logs are safe. No raw cache collection. Diagnostics use separate ingestion credentials, per-device rate/size limits, short retention and a deletion/export workflow. The admin interface exposes aggregated diagnostics and only authorized per-device reports. Define actual data inventory, notices, legal basis, retention and deletion before deployment.

## 6. Proposed API (not implemented)

| Method and path | Purpose |
|---|---|
| POST /v2/device/pair | Start account/device pairing with short-lived challenge |
| POST /v2/device/token | Complete authorized pairing; no user password in request |
| POST /v2/licenses/redeem | Claim short product code for authenticated account/device |
| POST /v2/licenses/renew | Renew signed activation for registered device |
| POST /v2/devices/release | Authorized release of selected seat |
| POST /v2/diagnostics/events | Bounded opt-in allowlisted event batch |
| POST /v2/diagnostics/report | Explicitly approved sanitized crash report |
| GET /v2/health | Minimal public health status |

Admin API separate from client API, role-based authorization per object (support, licensing, diagnostics, security admin), MFA and immutable/off-host audit trail where feasible. Idempotency, rate limits, strict schema, TLS, no secret logging, CSRF/session security for web. Versioned contracts, migration tests and bounded offline retry. No remote arbitrary command execution, hidden monitoring or device lock/wipe.

## 7. MVP acceptance and sequence

1. Owner creates separate private repository; approve domain ownership, auth provider, data inventory and roles. Use synthetic data only in development.
2. Admin web, accounts/device inventory, audited short-code issuance and seat management. Test brute-force controls, concurrency, unauthorized access, key separation and backup/restore.
3. Isolated v2 redemption sandbox returning real signed test documents, preserve existing v1 activation and offline license verification.
4. EnoaOS client command/setup integration, explicit online pairing, offline profile and migration; verify bad signatures, replay, network failure, expired tokens and recovery. No change to setup GUI in this phase.
5. Consent-based diagnostics, redaction, queue bounds, purge, data export and retention tests. Production deployment only after end-to-end testing and review.

Do not claim accounts, collection, short-code redemption or server administration are operational until implemented and tested. Existing GUI and Enoa Security runtime are unchanged.
