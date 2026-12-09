# Android guest

The guest is intended to be a legally distributable, AOSP-derived x86_64 Android
image with VelDroid guest utilities. Nothing here is built yet. The candidate
routes, the device-model problem and the boot evidence to collect are in
`docs/GUEST-IMAGE.md`; read that before starting a build.

## Required capabilities (PRD 6.3)

Boot and shutdown · ART · Package Manager · APK install · persistent data ·
touch, keyboard and mouse input · networking · audio output · time sync ·
clipboard bridge · shared folders · rotation and resolution changes.

## Milestone 1 plan

1. Choose the AOSP tag and API level with a written ADR, weighing app
   compatibility, security support and build feasibility. ADR 0006 selects
   Android 15 / API 35 provisionally; the exact tag is pinned when built.
2. Produce a reproducible build environment (container image pinned by digest).
3. Build `aosp_x86_64-userdebug` with the required emulator-style devices:
   VirtIO GPU (2D initially), VirtIO tablet/keyboard, VirtIO net, HDA audio.
   **Open risk:** stock AOSP emulator targets assume goldfish/ranchu devices;
   prove the virtio device model with a boot log before claiming it works.
4. Add a small guest service for health, time sync and control messages.
5. Publish hashes and build provenance with every image.

## Guest utilities (planned)

- Boot-state reporting over a virtio-serial channel.
- Clipboard bridge gated by explicit host permission.
- Shared-folder mount requests, never automatic.
- Resolution/DPI application on host request.

## Rules

- Never commit images, vendor blobs or Google Mobile Services.
- Do not add Play Store or GMS without the relevant Google licensing.
- ARM-only applications are a separate, licensed translation problem; x86_64
  Android does not run ARM native code by itself.
- Pin known-good images; test upgrades explicitly.
