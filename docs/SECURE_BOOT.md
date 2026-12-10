# Verified boot and UEFI Secure Boot

EnoaOS uses its **own keys** (no Microsoft-signed shim). The chain of trust:

```
firmware db  --Authenticode-->  \EFI\BOOT\BOOTX64.EFI (EnoaBoot)
EnoaBoot (boot public key compiled in) --Ed25519-->  kernel.elf.sig, initrd.img.sig
kernel (update public key compiled in) --Ed25519-->  update packages (.enu)
kernel (license public key compiled in) --Ed25519-->  license keys
```

| Key | Type | Signs | Development copy | Release |
|---|---|---|---|---|
| Secure Boot **db** | RSA-2048 X.509 | `BOOTX64.EFI` (`sbsign`) | `keys/dev/secureboot/db.*` | `SB_DB_KEY`, `SB_DB_CERT` |
| **boot** | Ed25519 | kernel, RAM disk | `keys/dev/boot/` | `BOOT_KEY`, `BOOT_PUBKEY` |
| **update** | Ed25519 | update packages | `keys/dev/update/` | `UPDATE_KEY`, `UPDATE_PUBKEY` |
| **license** | Ed25519 | license keys | `keys/dev/` | `LICENSE_PUBKEY` |

The development PK and KEK in `keys/dev/secureboot` exist only to enroll
test machines (QEMU, a spare PC). EnoaSoft does not own the PK of anyone's
computer; a release ships only the db certificate.

## What EnoaBoot checks

- Signatures are 64-byte Ed25519 signatures over
  `"EnoaOS boot v1\0" + kind + "\0" + SHA-512(file)` with kind `kernel` or
  `initrd` (`tools/enoa-boot-sign.py`), so a kernel signature cannot be
  replayed for a RAM disk.
- **Secure Boot on** (`SecureBoot` variable = 1): a kernel or RAM disk with a
  missing or wrong signature is refused before it runs. An A/B slot whose
  kernel fails is skipped for the previous system (docs/UPDATES.md).
- **Secure Boot off**: the loader verifies and only warns, because anyone
  could replace the loader itself then. This keeps local development simple.
- Phase 1 of the loader prints whether Secure Boot is on; each verified file
  prints `podpis kernel: overen` / `podpis initrd: overen`.

## Using it on a PC

1. Download `EnoaSoft-SecureBoot-db.cer` from the release (its SHA-256 is in
   `SHA256SUMS`).
2. In the firmware setup: Secure Boot -> Key Management -> **db** ->
   "Append / Enroll from file", choose the `.cer` from a FAT32 USB stick.
   Keep the existing keys so other systems keep booting.
3. Enable Secure Boot and start EnoaOS.

Firmware menus differ; some only accept keys in "Setup Mode" (after
clearing the PK), then the machine owner enrolls their own PK/KEK, the
vendor db entries they want and the EnoaSoft db certificate.

## Key management

- **Storage**: the db, boot, update and license private keys stay on the
  offline signing machine; `make release` refuses development keys (by
  fingerprint, `tools/release-check.py`), mismatched pairs, missing `sbsign`
  and a boot key shared with the license or update key, and checks that the
  ISO embeds the expected keys and no development key.
- **Rotation of the db key**: sign the loader with the new key, publish the
  new `.cer`; users add it to db, and the old certificate is removed (or
  added to **dbx**) once every supported release is signed with the new key.
- **Rotation of the boot key**: a new loader embeds the new boot public key
  and is shipped through an update (the loader is installed after a
  confirmed start of the new slot); kernels are signed with the new key from
  that release on.
- **Revocation**: a compromised loader is revoked by adding its Authenticode
  hash or the db certificate to **dbx**. Old signed kernels stay valid for
  the boot key; a minimum kernel version in the loader (anti-rollback) is on
  the roadmap.

## Testing

`make test-secure-boot` (needs `sbsign` and `virt-fw-vars`) enrolls the
development PK/KEK/db into a copy of OVMF's variable store and checks: the
original system boots with Secure Boot on; a changed kernel, a kernel without
signature and a changed RAM disk are refused by EnoaBoot; a loader signed
with a foreign key and an unsigned loader are refused by the firmware; with
Secure Boot off a changed kernel only gets a warning.
