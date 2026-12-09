# Building QEMU for VelDroid

> **Status: draft build plan, not yet executed.** Issue #2 tracks the first
> reproducible build on real hardware. A manual GitHub Actions probe
> (`.github/workflows/qemu-windows.yml`) now runs this recipe on a hosted Windows
> runner and records the result; until a run is green, treat every step below as
> unproven. No QEMU binary is committed. When a route succeeds, its exact
> commands, hashes and logs replace the placeholders in this document.

VelDroid does not ship the QEMU binary in git. It ships a pinned, reproducible
build as a release artifact, with the corresponding source available under
GPLv2. This document defines what "pinned" means and what must be verified
before a binary is allowed near a user.

## Pinned inputs

Every field must be filled before the artifact is published. Empty fields mean
"not built yet", not "use the latest".

| Field | Value |
| --- | --- |
| QEMU version | _record exact release, e.g. `X.Y.Z`_ |
| Source tag / commit | _record full commit hash_ |
| Source tarball URL | _record URL_ |
| Source SHA-256 | _record hash_ |
| Build host (Windows build) | _record_ |
| Compiler and version | _record_ |
| Configure arguments | _record verbatim_ |
| Patches applied | _none, or list with hashes_ |
| Binary SHA-256 | _record after build_ |
| Built by / date | _record_ |

The same information belongs in `third_party/qemu/PROVENANCE.md` once that
directory exists. Do not fill this table from memory: copy it from the build log.

## Requirements

- **WHPX needs the Windows Hypervisor Platform headers and import library**
  (`WinHvPlatform.h`, `WinHvEmulation.h`, `WinHvPlatform.lib`). These come from
  the Windows SDK, not from MinGW-w64. A MinGW build will report WHPX as
  unavailable unless the SDK headers and library are made visible to it. This is
  the single most likely reason a "successful" build silently lacks acceleration.
- The Windows Hypervisor Platform feature must be enabled on the *build* machine
  for a runtime test, but the build itself only needs the SDK.
- MSYS2 provides the POSIX shell, `meson`, `ninja` and the MinGW toolchain. QEMU's
  build system expects that environment even when the compiler is not GCC.
- A clean build directory per attempt. QEMU's `configure` caches decisions
  aggressively; a stale cache hides a failed WHPX detection.

## Candidate route A — MSYS2 / MinGW-w64

This is the shortest path and the first one to try. From an MSYS2 **MINGW64**
shell:

```bash
pacman -S --needed git make diffutils pkgconf \
  mingw-w64-x86_64-toolchain \
  mingw-w64-x86_64-meson \
  mingw-w64-x86_64-ninja \
  mingw-w64-x86_64-pixman \
  mingw-w64-x86_64-libpng \
  mingw-w64-x86_64-SDL2 \
  mingw-w64-x86_64-glib2 \
  mingw-w64-x86_64-zlib \
  mingw-w64-x86_64-libiconv
```

MSYS2 no longer ships a `libslirp` package for MinGW. `--enable-slirp` therefore
falls back to QEMU's bundled slirp subproject, which needs network access during
configure. Record whether the wrap or a system library was used; they are not the
same artifact.

Then point the compiler at the Windows SDK for the WHPX headers and library.
The exact include/lib directories depend on the installed SDK version; record
them in the table above. A configure invocation of the following shape is the
starting point, not a proven recipe:

```bash
../qemu/configure \
  --prefix=C:/q/install \
  --target-list=x86_64-softmmu \
  --enable-whpx \
  --enable-slirp \
  --disable-docs \
  --disable-tools \
  --disable-guest-agent \
  --disable-werror
```

There is no `--enable-virtfs` here on purpose. QEMU's 9p/virtfs backend is not
built for Windows hosts, so shared folders need a different mechanism when
Milestone 6 reaches that work. Do not add the flag hoping it works.

The manual `QEMU Windows probe` workflow (`.github/workflows/qemu-windows.yml`)
runs this recipe on a GitHub-hosted `windows-2022` runner, with the Windows SDK
headers and import library copied into a private directory so the MSVC SDK's
`windows.h` does not shadow the MinGW one. It is manual-only, records the source
and binary hashes, and fails unless `WHPX YES` appears in the configure summary
and the required devices are listed. A green run still needs the runtime checks
below on real hardware before the binary is published.

Read the meson summary. `WHPX` must say `YES`. If it says `NO`, stop: a TCG-only
binary is not the artifact this project ships. Fix the SDK paths or move to
route B; do not relabel the result.

## Candidate route B — Clang/LLVM with the MSVC ABI

If route A cannot link the WHPX import library, the fallback is a Clang build
using the MSVC ABI and the Windows SDK, still driven from an MSYS2 shell for
`configure`/`meson`. This is more moving parts, not fewer, and it is only worth
trying after route A's failure is captured in the issue with the exact link
error.

Do not attempt a Visual Studio generator build: QEMU's build system is not a
CMake project and does not support being configured that way.

## Verification before publishing

Run these against the built binary, from a normal PowerShell prompt:

```powershell
.\qemu-system-x86_64.exe --version

# Must list "whpx". If it only lists "tcg", the build is not usable.
.\qemu-system-x86_64.exe -accel help

# Every device below is required by the launch planner.
.\qemu-system-x86_64.exe -device help |
  Select-String -Pattern 'virtio-gpu-pci|virtio-tablet-pci|virtio-keyboard-pci|virtio-net-pci|intel-hda'

# The windowed planner uses SDL and the audio-enabled planner uses DirectSound.
# A build without either starts and then fails on the first real launch.
.\qemu-system-x86_64.exe -display help
.\qemu-system-x86_64.exe -audiodev help
```

Record the output in the issue. Then boot a disposable guest and confirm:

1. `-accel whpx` is accepted and the guest runs with hardware CPU acceleration.
2. The guest display appears through the planned display device.
3. Keyboard and pointer input arrive in the guest.
4. User-mode networking gives the guest DHCP and outbound access.
5. Killing the host process leaves no orphaned QEMU process.

A binary that passes 1 but not 5 is not shippable. A binary that fails 1 is a TCG
build and must be labelled as such everywhere.

## Artifact contents

```
qemu-system-x86_64.exe
*.dll                     # runtime dependencies from the toolchain
share/                    # BIOS, keymaps, firmware QEMU expects at runtime
LICENSE                   # GPLv2 text
COPYING                   # if upstream separates it
SOURCE-OFFER.txt          # exact source URL, tag and how to obtain it
SHA256SUMS
```

Attach it to a GitHub release. Never commit the binary or the DLLs to the
repository: it bloats history and makes the source offer harder to audit.

## Licensing obligations

QEMU is GPLv2. Distribution requires:

- the complete corresponding source for the exact binary, including patches and
  build scripts;
- the license text and upstream notices;
- a written offer or a durable download location for the source.

Publishing the build recipe in this repository is necessary but not sufficient:
the source archive itself must be retained for as long as the binary is offered.
See `docs/LICENSING.md`.

## Failure log

Record failed attempts here so the next person does not repeat them.

| Date | Route | Failure | Resolution |
| --- | --- | --- | --- |
| — | — | — | — |
