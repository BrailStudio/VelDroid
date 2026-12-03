# ADR 0006 — Guest Android API level

**Status:** Accepted, provisional until the Milestone 1 boot gate · **Date:** 2026-12-03

## Context

The PRD leaves the guest Android version open (open question 1). The choice fixes
the guest image size, the security patch horizon, which games can install, and how
much of AOSP we must build. It is expensive to change later because the guest
kernel, device configuration and system image are all pinned to it.

Two constraints narrow the field before comparison:

- The guest must be **x86_64**. ARM translation is out of scope until its
  licensing is settled (see `docs/LICENSING.md`).
- The image must be **AOSP-derived and redistributable**. No Google Mobile
  Services, no Play Store, no non-redistributable vendor blobs.

That leaves the AOSP `aosp_x86_64` family of userdebug builds. The question is
which branch to track.

## Decision

Target **Android 15 / API level 35**, on the `android-15.0.0` release branch, with
the `aosp_x86_64` lunch target.

- The exact source tag (`android-15.0.0_rNN`) and every vendor/device overlay are
  recorded in `android/manifest.xml` when the first image is built. We pin a tag,
  never a floating branch.
- The guest is 64-bit only. A 32-bit `aosp_x86` image is out of scope: modern
  games ship 64-bit libraries, and maintaining two images doubles the test
  matrix for no product gain.
- No GMS, Play Store, or Google telephony/media add-ons.
- Updates are **image-level, not OTA**: a new image is built, signed, hashed and
  offered as a download, and existing instances keep their disk until the user
  chooses to migrate. Android's own updater is not used.

The decision is provisional until issue #3 produces a booting image. If the
reference hardware cannot boot API 35 within the M1 time budget, the fallback is
API 34 with the same device model — not an older release chosen for convenience.

## Why API 35

| Criterion | API 33 (Android 13) | API 34 (Android 14) | **API 35 (Android 15)** | API 36 (Android 16) |
| --- | --- | --- | --- | --- |
| Released | 2022 | 2023 | 2024 | 2026 |
| Remaining security window at end of 2026 | Shortest of the viable set | Short | **Multi-year** | Longest |
| Modern game/NDK expectations | Frequently below current target requirements | Borderline | **Current mainstream** | Ahead of most titles |
| AOSP x86_64 emulator maturity | High | High | **High** | Young |
| Build/bring-up risk | Lowest | Low | **Moderate** | Highest |
| Image size | Smallest | Small | **Larger** | Largest |

The deciding factor is support life. A new product that starts on a branch whose
security support ends during its own development is choosing a migration before
it has shipped. API 36 is newer but its x86_64 AOSP target is young and the
device model changes are not yet worth the bring-up risk; it is the natural
target for the first post-1.0 image update.

## Open risk: device model alignment

AOSP's emulator targets are built around the goldfish/ranchu virtual device
family. VelDroid's QEMU plan (ADR 0001) uses virtio devices: `virtio-gpu-pci`,
`virtio-tablet-pci`, `virtio-keyboard-pci`, `virtio-net-pci` and `intel-hda`.

These are not automatically interchangeable. The kernel, device tree, HALs and
fstab must be built for the device model we actually present. Issue #3 must
answer, with a boot log rather than an assumption:

1. Which AOSP target and kernel config produce a guest that boots on virtio?
2. Which HALs must be replaced or disabled when goldfish devices are absent?
3. Does the display path work with `virtio-gpu-pci`, or does the first proof of
   concept need a different display device?

If a virtio-native image is not reachable in M1, the honest fallback is to boot
the stock emulator device model and record it as a limitation, not to describe a
goldfish image as if it were the production device model.

## Consequences

- The guest image is larger and takes longer to build than an API 33 image; the
  image build must be cached and reproduced by digest.
- Newer Android enforces stricter SELinux, storage and background-execution
  rules. Some old games will fail for guest-policy reasons, not emulator bugs,
  and the compatibility report must distinguish the two.
- API 35 requires a newer host-side `adb` and build tools than API 33. Versions
  are pinned with the image, not taken from whatever is on `PATH`.
- The image is a separate signed artifact from the VelDroid binary, so a bad
  image update can be rolled back without reinstalling the application.

## Revisit triggers

Revisit this ADR when any of the following happens:

- AOSP stops publishing security patches for `android-15.0.0`.
- A game in the reference compatibility set requires a newer API to install.
- The M1 spike proves API 35 cannot boot on the reference hardware in budget.
- API 36 x86_64 builds become routine and pass the same boot and input checks.

## References

- PRD §5 (guest), §11.2 (Android image), open question 1.
- `docs/LICENSING.md` for image redistribution rules.
- ADR 0001 for the QEMU/WHPX foundation.
