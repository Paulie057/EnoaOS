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

## 8. Account recovery and compromise response (planned)

Self-service recovery: request by email; always return the same response regardless of account existence. The identity provider sends a single-use high-entropy HTTPS link to the existing verified mailbox, with a proposed 15-minute expiry. Store only a token digest, bind to account and reset purpose, enforce per-account/IP throttles and resend limits, and atomically consume at successful password replacement. A GET must not consume the token (mail link scanners); do not log link secrets or leak them via referrers/analytics. Use the fixed configured origin, not user-supplied host headers. Passwords are never emailed or visible to admins. Password hashing and reset are the responsibility of the identity provider.

Support-assisted compromise recovery: a dedicated MFA-protected support/security role can request a reset to the verified mailbox only, after independently verifying the owner. Cannot choose or view a replacement password, change recovery email as part of reset, or sign in as the user. For verified compromise, revoke online sessions/refresh tokens and pairing challenges, invalidate pending reset links, suspend cloud access temporarily if necessary, notify the owner and record actor/reason/outcome in the audit trail without secrets. Normal self-service resets revoke existing online sessions upon success. Short-lived access tokens and server-side session revocation checks bound the delay; do not promise instantaneous invalidation without verification. If the mailbox is compromised, use verified recovery codes, enrolled MFA or a separately reviewed recovery procedure; never redirect reset links to an arbitrary address supplied by support. Preserve local offline profile and existing signed-license semantics: resetting an online credential does not remotely change the local unlock secret, wipe disks or immediately invalidate offline licenses.

MFA/passkeys, recovery codes, recent sign-ins and device/session revocation are planned. SMTP service is isolated from admin and diagnostics; configure SPF/DKIM/DMARC and protect mail credentials. Test account enumeration, expired/reused tokens, concurrent redemption, mail-link scanners, revoked sessions, wrong account binding, rate limiting, compromised mailbox recovery, audit access and non-disclosure of passwords/tokens.

## 9. Enoa Cloud (planned separate storage module)

One EnoaSoft account across OS, licensing, account portal and cloud. Proposed cloud.enoaos.cz web access on the same identity provider, later native Enoa Files integration. Account registration grants 5 GB logical quota without a paid OS license. Proposed Cloud Plus: 100 GB total (not 105 GB), 80–100 CZK per month; working example 99 CZK/month. Tariffs, taxes, payment provider, cancellation, refunds and contractual terms require owner approval. Do not collect real payments or provision real users in the MVP.

Suggested topology: web/client -> authenticated Cloud API -> metadata and quota transactions in PostgreSQL -> isolated S3-compatible private object storage. Redis is optional for jobs/cache, never the quota source of truth. File content is not a diagnostics dataset. Use account-scoped object IDs, short-lived scoped download/upload grants, TLS, encryption at rest with separate key management, no public bucket or unreviewed sharing. Service encryption is not end-to-end encryption. Support/admin sees quotas, health and counts, not arbitrary file content; define and audit any exceptional access separately. Dedicated storage service account cannot read passwords, license signing keys or admin secrets.

Quota units for product display: decimal GB (1 GB = 1,000,000,000 bytes), Free = 5,000,000,000, Plus = 100,000,000,000 bytes. Reserve capacity transactionally before accepting uploads, count committed bytes plus in-flight reservations, release expired/cancelled reservations, handle retry idempotency, concurrent uploads, multipart limits and crash reconciliation. Keep version/trash usage visible and bounded within quota; never assume compression or deduplication to guarantee capacity. Enforce global admission/reserve limits on top of user quotas. Reject path traversal and cross-account object access; sanitize filenames and metadata; do not automatically execute uploaded content. Preview/sharing/sync/version history require separate implementation and tests. Native sync uses explicit user-selected directories, not automatic collection of local documents or caches.

Subscription change: on cancellation or failed payment, propose 30-day grace/read-download access; if over free quota, disable new uploads without blocking export. No silent file deletion. Retention and deletion notices, explicit recovery windows, account export/deletion and lawful access policy require approval before launch. Billing entitlement and storage quota are separate from EnoaOS license edition. Use authenticated, replay-safe payment webhooks, idempotent billing records and audited quota changes.

### Initial storage capacity scenario

Owner reports Ryzen 9, 256 GB RAM and approximately 2–4 TB storage, drive type and usable/redundant capacity not yet confirmed. Capacity rather than RAM is the first limiting assumption. Use decimal units. With 20% headroom and 2 or 4 TB *usable before headroom* (not raw mirrored capacity), user quota budget is 1,600 or 3,200 GB: 320 or 640 fully utilized Free accounts, or 16 or 32 fully utilized Plus accounts. Mixed admission: 5 × Free + 100 × Plus <= budget in GB. Example with 4 TB usable: 200 Free + 20 Plus = 3,000 GB of promised quota, leaving 200 GB of admission headroom within the 3,200 GB budget. At 99 CZK/month, 20 Plus subscriptions yield 1,980 CZK gross/month before costs/tax/payment fees. If 2–4 TB is total raw capacity of a two-way mirror, usable capacity is approximately 1–2 TB before overhead: only 160–320 Free or 8–16 Plus accounts at 20% headroom. These are illustrative ceilings before metadata/versioning/backup overhead, not performance or profitability claims. Do not overpromise quotas based on average usage.

Before public beta, inventory disk models, count, SMART/health, capacity and SSD/HDD type; verify redundancy, independently restorable off-host backups (mirror is not backup), power/network resilience, bandwidth and measured read/write throughput. Never use the same sole disk/server as the only copy of customer files. Separate data volume from OS/DB and monitor capacity, backup age, failed jobs, latency, disk health and recovery. No production storage deployment authorized here.

### Cloud delivery phases

1. Private repo: account recovery through selected identity provider, mail sandbox, roles/MFA, audited session revocation.
2. Storage quota and metadata service, isolated object store with synthetic files; test cross-tenant access, quota races, upload interruption, download and deletion, restore from backup.
3. Web file manager and limited invite-only beta after actual hardware/backup tests; no paid promises yet.
4. Billing and Plus entitlement, downgrade/export workflows, optional versioning.
5. Native Enoa Files client and selected-folder synchronization after safe authentication, bounded cache and conflict handling are tested.

No new repository, DNS, production service, storage provisioning, user data collection or subscription activation is part of this documentation change.
