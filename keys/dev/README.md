# Development signing key - NOT FOR PRODUCTION

This key pair exists so that anyone can build EnoaOS, issue test licenses and
run the automated tests. **It is public on purpose.** A kernel built with it
shows `DEV KEY` in `license` output and accepts licenses anyone can create.

Official EnoaOS releases are built with EnoaSoft's production public key:

```sh
python3 tools/enoa-license.py keygen --out ~/enoasoft-keys/prod   # once, on an offline machine
make LICENSE_PUBKEY=~/enoasoft-keys/prod/public.key
```

The production `private.pem` must never be committed, uploaded or copied to
an EnoaOS machine. `.gitignore` blocks `keys/prod*` and `*.pem` outside this folder.
