# Enoa Security — proposed quarantine and recovery design

Status: initial read-only scanner prototype implemented; no production malware definitions, automatic detection, quarantine, or lockdown yet.

## Goals

Keep the installed OS and developer tools responsive. Detect known malicious files and verify signed system-file manifests; distinguish an infected file from an integrity mismatch or an unfamiliar executable. Do not equate an unsigned or unknown binary with malware. Avoid permanent lockout and data loss.

## Response policy

- Normal: no full-disk scanning at boot; scan newly installed or explicitly launched executables, use bounded cached results keyed to file identity and content digest, and invalidate on changes. Schedule optional incremental scans with I/O and memory budgets.
- Suspected: deny launch of the affected object, show the detection and evidence, permit review. A heuristic or failed read alone must not trigger global quarantine.
- Confirmed: show a trusted full-screen "Systém je v karanténě" recovery UI, suspend ordinary application launch, isolate affected processes and non-recovery network activity if supported, and allow authenticated recovery tools. Never block recovery, sign-in for an administrator, accessibility or safe shutdown. No irreversible system lock, ransom, secret override, or forced deletion.
- Recovery: isolate the affected file into a protected store, preserve original path/digest/detection metadata, and offer authorized delete or restore after review. For a system component, use a verified clean replacement or signed recovery medium instead of deleting a boot-critical file. Keep user documents recoverable. Use transaction-safe persistent incident records with power-loss recovery; if records fail validation, enter recoverable diagnostic mode.
- Recheck: perform a complete scan of the defined mounted local volume scope using current signed definitions and system manifests; report skipped/inaccessible files and I/O errors, never silently count them clean. Leave quarantine only after active confirmed threats are resolved and the full required scan finishes successfully, or via a documented authenticated recovery override with clear warning and audit record.

## Implementation stages

1. Read-only scanner in a bounded user-space service: streaming SHA-256, independently authenticated signature manifests, exact-match fixtures, explicit unknown/error status. No actual malware samples in the repository or CI. Use synthetic harmless marker files and signed test manifests.
2. Enforce launch checks in native ELF and EWCL paths, scanning the same bytes actually loaded (avoid time-of-check/time-of-use bypass); a signature check is not behavioral sandboxing. Reuse trusted package verification when applicable.
3. Protected quarantine store and incident journal; atomic isolation, no automatic destructive deletion, verified restore, reboot and power-loss tests.
4. Recovery-only UI and centralized policy for every ordinary launch path, including CLI, desktop, child processes and installers. Prevent untrusted apps from spoofing security decisions. Test authenticated recovery and false-positive override before enforcing.
5. Signed definition updates with pinned trust roots, rollback protection and offline recovery; eventually monitored writes and optional heuristics. Never claim unknown-threat detection or complete protection without evidence.

## Resource goals and tests

No busy polling; demand-driven work, bounded streaming buffers (initial target 64 KiB), throttled disk scans and cancellation between files. Measure idle and scanning CPU/RAM on identical QEMU configurations. Test false positives, tampered signatures, inaccessible volumes, interrupted scans, corrupted journals, quarantine restore and safe boot recovery. The current OS does not provide complete per-user isolation or a hardened malware sandbox. Do not run live malware as a compatibility test.

## First implementation: read-only signature scanner

The `secscan PATH` command streams a regular file through the existing SHA-512 implementation (no new cryptographic library). It uses a 4 KiB scratch buffer and yields between reads. It compares the digest against one embedded harmless test signature, for the exact 22 bytes ENOA-SECURITY-TEST-v1 followed by LF. The result is TEST_SIGNATURE_MATCH or NO_KNOWN_MATCH; the latter does not mean a file is safe. Read errors, incomplete reads, nonexistent paths, directories and files larger than 128 MiB are not reported as clean. It is an explicit terminal command, not a resident scanner, and neither modifies files nor blocks execution. A read-only scan is not an immutable snapshot when files can be changed concurrently. No Ed25519 definition verification or production signing key is connected yet; existing crypto is available for that later stage. SHA-512 was chosen instead of the original proposed SHA-256 to reuse the existing implementation.

Added host tests for short reads, limits, exact digest matching and errors, plus a QEMU scenario comparing independent sha512sum results for harmless test/mismatch files and checking that the original bytes remain unchanged on disk. New scanner tests are pending CI. This prototype runs in the shell/kernel context for now; a user-space service and authenticated definitions remain next steps, before any automatic launch blocking or quarantine. Never test with live malware.

EWCL dependency: CI run 48777495346 passed host tests but failed to compile the new virtual-memory syscalls because the PMM header was missing. Commit b7d7cf520ad5ec557b039116ed0466236cf4ee41 fixes it. Repeat run 48778246401 passed build/ISO and host regression tests; actual PE32 memory runtime test still pending at observation. The scanner branch is stacked on that fix. Main unchanged.

## Status and screenshot

`security status` exposes the actual prototype capabilities and explicitly reports that real-time protection and quarantine are not implemented. CI captures the guest terminal showing the status and the harmless fixture scan. No change to enforcement or signature trust is implied.

## Native desktop center

The Start menu Ochrana entry and `security open` open a retained native Security window. The status shows manual-only SHA-512 fixture scanning, real-time protection inactive, quarantine unavailable, and the most recent scan verdict in the current login session. It does not expose a path or treat a no-match as proof of safety. The session state is reset at login. The center also accepts a file path and runs the same scanner with Enter or Prověřit. The shell handles bounded UTF-8 input, displays a scanning state, and executes the scan outside the framebuffer interrupt guard. Scanning is synchronous in the shell (cooperative yields), not a background service; no cancellation or automatic quarantine is added. CI captures the actual guest center after the harmless test match and preserves file bytes.

## Authenticated definition format v1 (host-tested foundation)

ENOASIG1 defines a bounded binary manifest: 8-byte magic, nonzero little-endian uint64 sequence, uint32 count (1–4096), zero uint32 reserved, strictly ascending unique SHA-512 digests and a detached 64-byte Ed25519 signature appended to the file. The signature covers all preceding bytes. The verifier takes an independently trusted public key and minimum acceptable sequence, clears any previous view on failure, rejects malformed/truncated/duplicate entries and verifies before exposing binary-search lookup. Verified views borrow immutable caller-owned memory. The checked-in test key and harmless fixture are exclusively host-test inputs; the real scanner is unchanged. No production trust anchor, persistent rollback floor, update installation, enforcement, real malware definitions or quarantine is enabled. A future integration needs an independent offline definition signing key, validated owned storage and atomic persistent sequence state; neither license, boot nor OS update keys should be reused.

## Offline definition tooling and scanner adapter

`tools/enoa-security-defs.py build --key PRIVATE.pem --sequence N --digest-list hashes.txt --out definitions.bin` creates a sorted, signed ENOASIG1 manifest from one SHA-512 hex digest per line. `verify --pub PUBLIC.key --min-sequence N definitions.bin` independently validates the format, signature and floor. Inputs are bounded, duplicates refused, output is exclusive (no overwrite); keys must be generated and held independently offline. The CLI test uses ephemeral keys only. The freestanding scan_verified adapter combines authenticated lookup with the existing streaming scanner and distinguishes DefinitionMatch, TestMatch, NoKnownMatch, ReadError, TooLarge and Unavailable. A failed verification cannot be passed off as a successful scan. This adapter is tested but is not yet invoked by the guest shell; there is still no production key, persistent rollback floor or database installation service. GUI and ordinary secscan behavior remain unchanged.

## Guest signed-definition diagnostics

Administrator-only `secdefs verify PUB DB` and `secdefs scan PUB DB FILE` read bounded files inside the actual guest, accept quoted paths, copy the database into privately owned kernel memory, verify against the explicitly supplied raw Ed25519 public key, and optionally stream a file with the verified adapter. The output is labeled LOCAL_DIAGNOSTIC / VERIFIED_LOCAL: a successful signature is relative to the operator's key, not evidence of EnoaSoft trust. Nothing is installed, persisted, modified or used for execution decisions; no persistent sequence floor is claimed. Ordinary secscan and the GUI remain unchanged. The QEMU integration generates a disposable key on the host, copies only public keys and harmless signed manifests, checks valid/mismatching signatures and both test/definition verdicts, and compares file bytes after scanning. A production integration still requires a separate pinned trust anchor and durable rollback policy.

## Experimental build-pinned boot-lifetime database

Normal builds have no Security definition trust anchor and `secdb status` reports DISABLED. An experimental build may set `SECURITY_DEFS_PUBKEY=/path/to/independent-raw-public.key`; the generator rejects missing/malformed/zero keys, the known fixture key and reuse of the configured boot, license or update key. Changing or clearing the build setting regenerates the include. Release preflight refuses this experimental configuration. No private key belongs in the repository or guest.

`secdb load DB` is administrator-only, copies and verifies a bounded candidate against the build-pinned key, rejects older sequences and same-sequence conflicting entries, and retains the previous database on error. Exact same-sequence content is idempotent. Owned digest storage is independent of the source file lifetime; access is serialized in the shell. `secdb scan FILE` uses that database and does not modify files. The store is boot-lifetime only, deliberately not persistent: restarting clears both definitions and the sequence floor. No ordinary secscan, GUI, launch path or real-time scanner uses it yet. Tests cover signed upgrades, rejected conflict and rollback, candidate ownership, disabled default and build-key generation. Default QEMU checks that a guest administrator cannot activate it without a configured key; a key-enabled guest integration and persistent A/B journal are future milestones.

## A/B definition recovery selector (experimental)

Administrator-only `secdb restore` reads two independently signed, bounded copies at `/etc/security-defs-a.bin` and `/etc/security-defs-b.bin` (protected by the existing /etc system-file policy). It authenticates each copy against the build-pinned key and current in-memory sequence floor, chooses the highest eligible sequence, rejects a signed equal-sequence conflict, and restores into the existing owned volatile store. Missing, truncated and invalidly signed copies are never interpreted as valid. If neither copy qualifies or the selected manifest conflicts with the active store, the active state is preserved. Default builds still refuse the command. No disk writes, slot installation or automatic boot restoration yet; copies would need to be provisioned by trusted offline tooling. This is not a persistent rollback guarantee: both files can be replayed by an offline disk adversary, and FAT provides no transactional write guarantee. Next steps are verified inactive-slot writes/readback, trusted persistent floor and reboot/power-loss tests. Host tests exercise highest sequence, corruption, missing slots, equal-sequence disagreement and rollback floor; the default guest test verifies restore is disabled without a build-time key.
