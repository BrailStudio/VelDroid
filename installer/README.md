# Installer

Milestone 7 deliverable. WiX Toolset is the current preference.

## Installer must

- Verify Windows 10 2004+ (build 19041) or Windows 11, x64.
- Verify free disk space and report the requirement honestly.
- Check virtualization prerequisites and explain failures without changing
  Windows settings.
- Install signed binaries and provision QEMU/Android components.
- Verify downloads by hash and, where available, signature.
- Create the documented directory layout (binaries separate from user data).
- Register the privileged service only when actually needed.
- Create shortcuts, verify the installation, and offer a clean uninstall.

## Uninstall must

- Ask explicitly whether instance data and keymaps are kept or deleted.
- Never delete user data silently.
- Remove the service and driver components it installed.

## Layout

```
C:\Program Files\VelDroid\      application binaries
C:\ProgramData\VelDroid\        shared images, instances, logs
%LOCALAPPDATA%\VelDroid\        per-user settings, keymaps, profiles
```

No installer code exists yet; this file records the contract before the build
pipeline is created.
