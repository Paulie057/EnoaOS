# Enoa Security — proposed quarantine and recovery design

Status: design only. Not a functioning antivirus, detector, quarantine, or lockdown implementation. Security work follows the current EWCL memory milestone.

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
