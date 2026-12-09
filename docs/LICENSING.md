# Licensing status

**Status: review incomplete. Treat this repository as all rights reserved until
the review is finished.**

VelDroid is intended to be distributable, but several components have licenses
that constrain distribution. Do not publish binaries, installers or guest images
until every row below is closed.

| Component | Typical license | Status |
| --- | --- | --- |
| VelDroid source (this repo) | Undecided | No license granted yet |
| VelDroid name and logo | Project brand assets | No separate license granted; all rights reserved |
| Qt 6 (desktop UI) | LGPLv3 / GPLv3 / commercial | Decision required before distributing binaries |
| QEMU | GPLv2 | Must ship license text, offer sources, keep modifications documented |
| AOSP / Android guest | Apache-2.0 plus per-package notices | Notice file required |
| VirtIO drivers | GPLv2 / BSD variants depending on package | Per-package review |
| ANGLE | BSD-3-Clause | Attribution required |
| gfxstream | Apache-2.0 | Notice file required |
| Google Play / GMS | Proprietary | **Not bundled, not supported** |
| zlib | zlib license (permissive) | 1.3.1, downloaded at configure time; retain the notice |
| ARM translation | Varies; often proprietary | Must be legally redistributable |
| WiX Toolset (installer) | MS-RL / MIT depending on version | Review at M7 |

## Rules

1. Never add a dependency without recording its license and version in this
   file.
2. Never bundle Google Play Store or Google Mobile Services.
3. Never distribute an ARM translation layer that is not explicitly licensed for
   redistribution.
4. Keep upstream copyright notices intact.
5. QEMU is GPLv2: shipping a modified QEMU means publishing the corresponding
   source and build scripts.

## Why no LICENSE file yet

Adding an open-source license is a product decision, not an engineering default.
Once the license review in PRD section 11.3 completes, either a `LICENSE` file or
a proprietary EULA will replace this note in a single commit.
