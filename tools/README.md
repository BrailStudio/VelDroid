# Developer tools

Planned utilities that support development but are not shipped in the product:

- `benchmark/` — host and guest measurement harness with a fixed schema so
  results from different machines stay comparable.
- `image/` — scripts that download, verify and unpack guest images.
- `keymap/` — profile migration and conflict dumps.
- `logs/` — parse and redact diagnostic bundles.

Rules:

- Tools may use Python; the runtime stays native.
- Never commit downloaded images, QEMU binaries or driver packages.
- Every generated artifact is addressed by version and hash.
