# Contributing

VelDroid is pre-alpha. The most useful contributions right now are correctness
fixes, tests and documented measurements — not feature volume.

## Ground rules

1. **Honesty over marketing.** Never label software rendering as hardware
   acceleration, never claim a game is supported because its APK installs, and
   never state a performance number that was not measured on a documented
   system.
2. **No silent system changes.** Do not add code that enables Windows features,
   edits hypervisor settings or disables security mitigations without an
   explicit, informed user action.
3. **Keep boundaries.** The UI does not build QEMU command lines. Keymaps do not
   live inside the guest. Configuration is validated data.
4. **Tests come with behaviour.** Every rule added to `core`, `virtualization`,
   `graphics` or `gaming` needs a unit test.

## Workflow

```powershell
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Create a branch, keep commits focused, and open a pull request using the
template. CI must be green. Do not commit build output, guest images
(`*.qcow2`, `*.img`), logs or support bundles.

## Code style

- C++20, 4-space indent, `clang-format` with the repository `.clang-format`.
- `snake_case` functions, `PascalCase` types, trailing `_` for private members.
- Public headers live under `<library>/include/veldroid/<area>/`.
- Prefer `std::optional` / validation reports over exceptions at API boundaries.
- QML: components in `apps/desktop/qml`, colours and spacing only from `Theme`.

## Commit messages

```
area: imperative summary

Optional body explaining why, not what. Reference the milestone or issue.
```

Areas: `core`, `virtualization`, `graphics`, `gaming`, `desktop`, `docs`, `ci`,
`build`.

## Reporting compatibility data

If you test a game, include: host CPU/GPU/RAM, Windows build, VelDroid commit,
QEMU version, image version, renderer, resolution, FPS cap, average FPS, 1% low
FPS, and observed issues. Results without hardware context are not comparable and
will not be merged into the compatibility list.

## Licensing

By contributing you confirm you have the right to submit the code and that it
does not introduce a dependency whose license conflicts with `docs/LICENSING.md`.
