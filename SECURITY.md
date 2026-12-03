# Security policy

VelDroid runs a virtual machine and may eventually install drivers and a
privileged service. Security reports are taken seriously.

## Reporting a vulnerability

Use GitHub's private vulnerability reporting (Security → Advisories → Report a
vulnerability) on this repository. Do not open a public issue for a
vulnerability, and do not attach support bundles that contain personal paths or
guest data.

Please include: affected version/commit, Windows build, reproduction steps,
impact, and whether guest data or host files are exposed.

## Scope

In scope:

- IPC authentication and validation bypasses.
- Path traversal in instance, keymap or shared-folder handling.
- Command injection or argument injection into QEMU.
- Privilege escalation through the service or installer.
- Guest escape via a VelDroid-provided device or shared folder.

Out of scope:

- Bugs inside third-party Android applications.
- Anti-cheat detection of emulation (a compatibility fact, not a vulnerability).
- Issues that require the user to disable Windows security features.
- Missing hardening on a feature that does not exist yet.

## Security posture

- The desktop UI runs as a standard user.
- Privileged work is limited to installation and explicit component setup.
- IPC must be authenticated, versioned and validated.
- Downloaded images and updates must be hash- and signature-verified.
- Shared folders and USB devices require explicit user selection.
- VelDroid never disables Hyper-V, VBS, Credential Guard or Memory Integrity.
- Logs must not contain secrets, passwords or guest application content.
- Diagnostic bundles require explicit consent before upload.

## Supported versions

No version is supported for production use yet. The project is pre-alpha; fixes
land on `main` only.
