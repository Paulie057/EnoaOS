# Development signing key - NOT FOR PRODUCTION

This key pair exists so that anyone can build EnoaOS, issue test licenses and
run the automated tests. **It is public on purpose.** A kernel built with it
shows `DEV KEY` in `license` output and accepts licenses anyone can create.

`keys/dev/boot/` signs kernels and RAM disks for EnoaBoot and
`keys/dev/secureboot/` holds a development PK, KEK and db (RSA, X.509) for
enrolling test machines in UEFI Secure Boot (docs/SECURE_BOOT.md); like
everything here they are public on purpose and only for testing.

`keys/dev/update/` is the development key pair for update packages; it is
separate from the license key, like the production keys.

Official EnoaOS releases are built with EnoaSoft's production keys (docs/RELEASE.md):

```sh
python3 tools/enoa-license.py keygen --out ~/enoasoft-keys/prod   # once, on an offline machine
make LICENSE_PUBKEY=~/enoasoft-keys/prod/public.key
```

The production `private.pem` must never be committed, uploaded or copied to
an EnoaOS machine. `.gitignore` blocks `keys/prod*` and `*.pem` outside this folder.
