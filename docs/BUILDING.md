# Building VelDroid

## Prerequisites

| Tool | Version | Notes |
| --- | --- | --- |
| Windows | 10 2004 (19041) or 11, 64-bit | Target platform |
| CMake | 3.24+ | Presets require 3.24 |
| Compiler | MSVC 2022 / Clang / GCC 12+ | C++20 required |
| Git | any recent | `FetchContent` clones dependencies |
| Qt | 6.5+ | Desktop shell only |
| Ninja | optional | Used by the presets |

`FetchContent` downloads nlohmann/json and GoogleTest on first configure. zlib
1.3.1 is downloaded from `zlib.net` as a release tarball and checked against a
recorded SHA-256. A network connection is required once; subsequent builds reuse
`build/_deps`.

No dependency is installed system-wide. QEMU, the Android image and graphics
bridges are **not** part of this build yet.

## Core build and tests (no Qt)

```powershell
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Visual Studio users can configure directly:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Desktop shell

The desktop application is optional and off by default so CI does not need a Qt
installation.

```powershell
# Point CMAKE_PREFIX_PATH at your Qt installation, or set QTDIR.
$env:QTDIR = "C:\Qt\6.7.2\msvc2019_64"
cmake --preset desktop
cmake --build --preset desktop
.\build\desktop\veldroid_desktop.exe
```

Qt 6 is available under LGPLv3/GPLv3/commercial terms. Anyone distributing a
VelDroid build with Qt must satisfy those terms; see `docs/LICENSING.md`.

## Continuous integration

`.github/workflows/ci.yml` builds and tests the libraries on Windows and Linux.
`.github/workflows/desktop-shell.yml` builds the Qt shell and then starts it
against the `offscreen` platform plugin, failing the run if it exits early or if
Qt reports a QML problem while the main window is instantiated. That smoke test
proves the QML parses, resolves its types and binds at startup; it does not click
through the UI or exercise the file pickers, so a runtime bug behind a button
still gets past it.

The test first ran green on `5da5cde` (Desktop shell run #14). Getting there
exposed two build-configuration faults that compiling alone could not show: the
QML module was not placed under `:/qt/qml/` because `qt_standard_project_setup()`
was called without `REQUIRES 6.5` (QTP0001), and the files under `qml/`,
`pages/` and `components/` kept their subdirectory in the resource path, so
`loadFromModule("VelDroid", "Main")` could not find `Main`. The device now enables
QTP0001 and aliases every QML file to the module root. The step forces Qt's
diagnostics onto stderr (`QT_FORCE_STDERR_LOGGING`) because a `WIN32_EXECUTABLE`
has no console, and repeats its failure reason as a workflow annotation since
the raw logs are only readable when signed in.

## Presets

| Preset | Build type | Tests | Desktop | Warnings as errors |
| --- | --- | --- | --- | --- |
| `dev` | Debug | on | off | off |
| `release` | Release | on | off | on |
| `desktop` | Debug | on | on | off |

## Benchmark harness

The harness is standard-library Python and needs no build step:

```powershell
python tools/benchmark/veldroid_bench.py selftest
python -m unittest discover -s tools/benchmark -p "test_*.py" -v
```

See `docs/BENCHMARKING.md`. It records and validates measurements; it does not
create GPU measurements by itself.

## Troubleshooting

- **`FetchContent` fails offline** — configure once with network access, or
  vendor the dependencies and set `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON`.
- **MSVC warning C4819 / encoding** — the build passes `/utf-8`; make sure your
  editor writes UTF-8.
- **Qt not found** — clear the CMake cache after changing `QTDIR`.
- **Tests not discovered** — run the test executable directly; gtest discovery
  needs a working runtime DLL path on Windows.

## What this build does not do

It does not boot Android, ship QEMU, install drivers or modify Windows
features. Those are Milestone 1 deliverables.
