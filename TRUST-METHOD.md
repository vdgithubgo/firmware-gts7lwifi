# Owner trust bundle & root policies — method

How we produced the trust material for the SM-T870 port locally, without
anyone else's keys or binaries. Method only: no private keys, no Apple
components, and no hashes of our own bundle are published here. Everything
below was done host-side; none of it has been verified on hardware yet.

## Root policies (owner-signed)

`trusted-key.bin` / root policies are owner self-signed (RSA-3072) and can
be generated locally with the upstream UniXNU tooling
(`scripts/make-root-policies.py`, `kits/VerifiedRoot/tools/manifest.py`,
pure Python + openssl). Nothing in this chain has to come from the device
author.

Notes from doing it:

- The kernel build wants the **complete** `manifest.bin` (544-byte
  header+signature followed by the block hash table), not the
  `manifest.header.bin` that `make-root-policies.py` emits.
- `manifest.py` only signs a 160-byte header (image SHA-256, hash-table
  SHA-256, volume UUID, generation, anchor hash). The 4096-byte-block hash
  table can be computed anywhere; we computed hashes on the build box and
  signed the header on a separate machine so the private key never touched
  the build environment, then assembled
  `manifest.bin = header + signature + hashes`. Split signing was verified
  byte-identical against a placeholder record first (RSA PKCS#1 v1.5 is
  deterministic).
- Volume UUIDs must be the real ones read from the images (OS volume UUID
  from the raw stream, SystemOS UUID from its APFS superblock), not
  placeholders, for a bootable result. Placeholder 1 MiB images are enough
  to verify the compile chain only.

## Apple trust caches (from a public IPSW)

The Apple Static/System trust caches come from a public IPSW (iPad7,1
17.7.11 21H461 in our case). The upstream `ipsw.py` Range-extracts
individual members, so the multi-GB IPSW never has to be downloaded whole;
member SHA-256 values are pinned in `board.toml` and verified after
extraction. The two modules are then combined with the upstream
`bundle-ipsw-trust.py` into `original-static-system.trustcache`.

Image-shape gotcha: the OS member is UDIF (koly trailer, LZFSE chunks) —
what the userdata window carries is its decoded raw disk, not the .dmg
file. The SystemOS member is raw APFS, so file == raw image.

## Owner trust bundle (GPU plugin CDHashes)

The owner bundle appends our own module (the GPU plugin's CDHashes from
its `trust.json`) to the two Apple modules, unchanged, using the upstream
`make-owner-trust-bundle.py` (or `trust-append-module.py` to append to an
existing bundle). The resulting bundle SHA-256 goes into `board.toml`
`trust_cache_sha256`, and the payload build points `--trust-cache` at it.

Every plugin rebuild changes its CDHash, so the owner bundle must be
rebuilt in the same batch as the plugin — never reuse a bundle across
plugin builds.

## What we do not publish

Private keys, the assembled bundle, Apple trust-cache modules, and any
device-extracted binaries stay local. Reproduce them from your own device
and IPSW with the steps above.
