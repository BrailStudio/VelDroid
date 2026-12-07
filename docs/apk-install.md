# APK inspection and install flow

This page covers the host-side APK checks added for issue #17
(`packages/include/veldroid/packages/`). It does not describe a working
installer: the adb transport, progress reporting, cancellation and the desktop
UI do not exist yet.

## What is implemented

- `read_zip_directory()` reads only a ZIP central directory. File payloads are
  never decompressed, extracted or executed. Malformed, truncated, ZIP64 and
  oversized directories are rejected with an explanation.
- `inspect_apk_file()` accepts `.apk` files, requires `AndroidManifest.xml` at
  the archive root, and reports the native ABIs found under `lib/<abi>/`.
- `inspect_apk_entries()` exposes the same inspection for callers that already
  have entry names, which keeps the rules unit testable without a file.
- `inspect_apk_bundle()` unions the entry lists of a base APK and its split
  parts. Split installs are a documented flow in the product, but only the
  inspection half is implemented here.
- `parse_android_manifest()` reads Android binary XML and returns the package
  name, version code/name, `<uses-sdk>` levels or codenames, and the split name.
  Attribute names are resolved by name and namespace, with `android.R.attr`
  resource IDs as a fallback for obfuscated manifests. UTF-8 and UTF-16 string
  pools are supported. The input is bounds checked and rejected on malformed
  chunks or out-of-range indices.

## Architecture policy

The guest is Android 15 x86_64 without Google services (ADR 0006). No ARM
translation layer is bundled or promised.

| Found native libraries | Verdict | User-facing meaning |
| --- | --- | --- |
| none | `PureJava` | Architecture independent; can be installed. |
| `x86_64` present | `RunsNatively` | Matches the x86_64 guest. ARM libraries in the same package are ignored. |
| only `arm64-v8a` / `armeabi-v7a` | `ArmOnly` | Cannot run as-is; VelDroid ships no ARM translation. |
| `x86` only or another 32-bit ABI | `UnsupportedAbi` | The guest is x86_64 only; 32-bit libraries are not supported. |
| unrecognized `lib/<dir>/*.so` only | `UnsupportedAbi` | The ABI cannot be confirmed. |

These verdicts are inspection results, not compatibility claims. An installed
app still starts as `Unverified` in `GameProfile` until it is tested on listed
hardware.

## Formats and split installs

- `.apk` is the only single-file format accepted.
- `.apks` bundlesets and `.xapk` files are rejected with a message that points
  at the split flow instead of failing generically. A bundleset is a ZIP of
  APKs; extracting and installing it without the documented flow would hide
  which parts were used.
- The split flow is: choose the base APK plus every `split_config.*` part, call
  `inspect_apk_bundle()`, show the combined verdict, then install the set in
  one transaction. Every part must contain a manifest. The transaction is not
  implemented yet.

## Trust and uninstall

The product must show an untrusted-source notice once and state that users are
responsible for the trustworthiness and licensing of APKs they install
(`docs/PRD.md`, section 6.4). That notice is a UI requirement; it is not emitted
by this library.

Uninstall must say whether application data is kept or removed. Nothing here
removes data; the future uninstall flow must ask the guest and report the answer
rather than assume.

## Limits

- `AndroidManifest.xml` is parsed as binary XML by `parse_android_manifest()`,
  but the APK reader does not extract entry payloads yet: the manifest is
  normally deflated, so `inspect_apk_file()` still returns only ABI data. A
  decompressor or a stored-manifest path is required before the installed-app
  record can be filled from a real APK.
- APK signatures are not verified. Do not present an inspected package as
  trusted.
- Compression payloads and local headers are not validated; a package that
  passes inspection can still fail at install time.
- There is no adb transport, no progress, no cancellation and no rollback.
- No APK size limit is enforced beyond the central-directory limit.
