# APK inspection and install flow

This page covers the host-side APK checks added for issue #17
(`packages/include/veldroid/packages/`). It does not describe a working
installer: the adb transport, progress reporting, cancellation and the desktop
UI do not exist yet.

## What is implemented

- `read_zip_directory()` reads only a ZIP central directory. Names and sizes are
  exposed; entries are not extracted. Malformed, truncated, ZIP64 and oversized
  directories are rejected with an explanation.
- `read_zip_entry()` reads one entry, supporting stored and deflated data with a
  caller-supplied output cap. The declared size is checked before decompression,
  and the produced size must match the central directory.
- `inspect_apk_file()` accepts `.apk` files, requires `AndroidManifest.xml` at
  the archive root, reports the native ABIs found under `lib/<abi>/`, and reads
  the manifest through `read_zip_entry()`. The manifest metadata is attached to
  `ApkInspection::manifest` when it can be decompressed and parsed; otherwise
  the ABI verdict still stands and `warnings` explains the gap.
- `inspect_apk_entries()` exposes the same ABI inspection for callers that
  already have entry names, which keeps the rules unit testable without a file.
  It cannot fill `manifest`, because entry names carry no payload.
- `inspect_apk_bundle()` unions the entry lists of a base APK and its split
  parts. Split installs are a documented flow in the product, but only the
  inspection half is implemented here.
- `parse_android_manifest()` reads Android binary XML and returns the package
  name, version code/name, a literal `<application android:label>`, `<uses-sdk>`
  levels or codenames, and the split name. Attribute names are resolved by name
  and namespace, with `android.R.attr` resource IDs as a fallback for obfuscated
  manifests. A label or `versionName` that points at a resource is recorded as a
  resource id, not guessed. UTF-8 and UTF-16 string pools are supported. The
  input is bounds checked and rejected on malformed chunks or out-of-range
  indices.
- `resolve_string_resource()` reads a compiled `resources.arsc` table and
  resolves one `TYPE_STRING` entry for a resource id. It bounds-checks every
  chunk, supports the sparse and 16-bit entry offset encodings, and prefers the
  default configuration over the first alternative configuration. Complex
  (map/array) entries, non-string values and missing entries are reported as
  unresolved rather than guessed.
- `inspect_apk_file()` uses that reader to resolve recorded label and
  `versionName` references when the archive contains `resources.arsc` (64 MiB
  cap). Resolved values replace the empty fields; an unresolved reference stays
  empty and adds a warning.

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

- `AndroidManifest.xml` is read from deflated or stored entries, but a manifest
  that fails to decompress or parse only produces a warning: the inspection
  still returns an ABI verdict without package metadata. Do not show an empty
  package name; show the warning instead.
- Resource references in the manifest are resolved only when `resources.arsc` is
  present and holds a `TYPE_STRING` entry for the id. The reader prefers the
  default configuration and falls back to the first other configuration; it does
  not chase a reference that points at another reference. A missing table, a
  missing entry, a complex (map/array) entry or a malformed table leaves the
  field empty and reports a warning instead of guessing.
- Split parts are inspected as entry lists (`inspect_apk_bundle()`), so their
  manifests and resource tables are not read. References in split manifests stay
  unresolved until the split install flow exists.
- APK signatures are not verified. Do not present an inspected package as
  trusted.
- Local headers are checked for signature and bounds, but entry names are not
  compared with the central directory copies, and data descriptors are ignored.
  A package that passes inspection can still fail at install time.
- There is no adb transport, no progress, no cancellation and no rollback.
- No APK size limit is enforced beyond the central-directory limit and the
  8 MiB manifest cap.
