# Android guest image plan

> **Status: not built and not booted.** This document narrows issue #3. Nothing
> below has been run in this repository, no image exists, and no compatibility is
> claimed. A route is only "chosen" after a boot log proves it.

VelDroid needs a legally distributable, AOSP-derived x86_64 Android image that
boots on the pinned QEMU build from `docs/QEMU-BUILD.md` with the device model
the launch planner emits (VirtIO GPU, tablet, keyboard, net, HDA audio and a
virtio-serial control channel).

The hard part is not obtaining an Android image. It is that **the stock Android
emulator image and mainline QEMU do not share a device model**:

- AOSP emulator targets (`aosp_x86_64`, `aosp_cf_x86_64_phone`) are built for
  the Android emulator's board (`ranchu`, derived from goldfish) and, for
  Cuttlefish, for crosvm.
- Mainline QEMU has no `ranchu` machine and no goldfish display/input devices.
- A guest built for ranchu expects goldfish devices; a guest built for virtio
  expects virtio devices. One guest does not silently serve both.

So the project must either change the guest, change the VMM, or change the ADR.
Do not paper over this with a launch command that starts QEMU and produces a
black screen.

## Candidate routes

| Route | What it is | Effort | Main risk | Status |
| --- | --- | --- | --- | --- |
| A. Stock emulator target on the emulator QEMU fork | `aosp_x86_64-userdebug` (ranchu) on the AOSP QEMU fork with WHPX | High | Windows build of the fork; goldfish instead of virtio; ADR 0001/0006 conflict | Not tried |
| B. Custom virtio AOSP device target | AOSP device config for QEMU `q35` + virtio PCI, GKI kernel | Very high | Real AOSP board port; boot flow, AVB, graphics | Not tried |
| C. Cuttlefish guest under mainline QEMU | Reuse Cuttlefish images and their virtio drivers | High | Cuttlefish boot flow assumes crosvm; crosvm is not a Windows host option | Not tried |
| D. Third-party x86 Android image | Android-x86 / Bliss-style PC images | Low to boot | Licensing and provenance; not a clean AOSP-derived ship | PoC only |

Route D is useful for a five-minute sanity check of QEMU and the host, but it is
not a shippable guest. Do not present it as the product image.

## First experiment (do this before any UI)

The goal is a serial console log, not a window. Pick one route, boot headless,
and capture:

1. QEMU's stderr/stdout with `-serial file:boot.log` and `-d guest_errors`.
2. The kernel command line and the last 200 lines of `dmesg`.
3. Whether `virtio_gpu`, `virtio_input`, `virtio_net`, `virtio_pci` and
   `virtio_console` probe successfully.
4. `getprop ro.build.version.sdk`, `ro.product.cpu.abi`, `ro.build.type`.
5. A screenshot only after the serial log shows `init` starting and the display
   device probing. A black window is not a boot.

Record the result in issue #3 with the QEMU commit and image hash. A route that
cannot reach `init` is rejected, not "almost working".

## Route A notes

- Build target: `aosp_x86_64-userdebug` (verify the exact product name for the
  pinned tag; do not copy it from memory).
- Expected output directory: `out/target/product/generic_x86_64/`. Record the
  real path and every image filename from the build.
- The emulator QEMU fork is GPLv2. Building it for Windows is a second
  reproducibility project on top of the guest build, and its device model is
  goldfish, which the current launch planner does not target. Choosing this
  route requires a superseding ADR, not a quiet flag change.
- `-userdebug` is chosen for diagnostics (root shell, `adb root`). It is not a
  release configuration. Shipping a `-user` build is a separate step.

## Route B notes

- AOSP device configuration for a generic virtio machine, a GKI kernel with
  virtio PCI drivers, and an init/VINTF setup that does not require goldfish
  HALs.
- This is the only route that keeps mainline QEMU, WHPX and the virtio device
  model in the same design as ADR 0001 and ADR 0006.
- It is also the route most likely to take weeks. Budget for a board bring-up,
  not a build-flag change.
- Graphic bring-up is 2D first. Do not claim GPU acceleration until a renderer
  is measured; software rendering stays labelled as software.

## Route C notes

- Cuttlefish (`aosp_cf_x86_64_phone`) already runs on virtio (GPU, input, net,
  vsock) under crosvm. Its kernel and system image are closer to the target
  device model than ranchu.
- The blocker is the boot environment: Cuttlefish's launcher, bootconfig,
  vbmeta/AVB handling and crosvm-specific devices are not mainline QEMU flags.
  Reproducing them is its own project.
- crosvm on Windows is not a supported path for Android Cuttlefish; do not
  assume a WHPX backend makes it one without a boot log.

## Build environment (all routes)

- Linux build host. AOSP does not build on Windows; Windows is the runtime host.
- Pin the `repo` manifest tag and record it. ADR 0006 selects Android 15 /
  API 35 provisionally; the exact `android-15.0.0_r*` tag is chosen and recorded
  when a build succeeds.
- Pin the container image or VM image used for the build by digest. The host
  distribution version alone is not a pin.
- Disk: plan for hundreds of gigabytes for a full checkout plus `out/`.
- Do not build with `USE_CCACHE` values that are not recorded in the provenance.

## Provenance record

Fill this table in `android/PROVENANCE.md` (to be created with the first image,
not before it) and attach the build log.

| Field | Value |
| --- | --- |
| AOSP manifest URL and tag | _record_ |
| Manifest commit | _record_ |
| Build target | _record_ |
| Build host image digest | _record_ |
| JDK version | _record_ |
| Kernel source and commit | _record_ |
| Image filenames and SHA-256 | _record each_ |
| Guest kernel command line | _record_ |
| Boot log | _attach to issue #3_ |
| Built by / date | _record_ |

## Rules

- No GMS, Play Store, Play Services or Google vendor apps.
- No unredistributable blobs. A binary that "just works" but cannot be
  redistributed is not a VelDroid guest.
- AOSP prebuilts have their own notices. Keep them; do not strip them.
- Do not commit images to git. Publish them as release artifacts with hashes and
  a source/build record, or link a durable download.
- Do not describe a booted image as "supported" until input, audio, networking
  and APK install have been tested on the reference PC.
- Keep ARM translation out of this document. It is a separate licensing and
  engineering problem.
