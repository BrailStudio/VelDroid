# VelDroid --- Product Requirements Document (PRD)

**Document version:** 1.0\
**Status:** Proposed / Engineering baseline\
**Date:** 2 December 2026\
**Product:** VelDroid\
**Category:** Windows Android emulator\
**Target operating systems:** Windows 10 (64-bit, version 2004 or later)
and Windows 11 (64-bit)\
**Core foundation:** QEMU-based virtualization with a custom AOSP-based
Android guest\
**Primary audience:** Android gamers and app users, especially people
using entry-level and mid-range Windows PCs

------------------------------------------------------------------------

## 1. Executive summary

VelDroid is a Windows desktop application that runs Android applications
and games inside a managed virtual Android device. It aims to compete
with established Android gaming emulators by combining:

-   Efficient operation on modest Windows PCs.
-   Configurable Low, Medium and High performance profiles.
-   Reliable Android application support.
-   A comprehensive keyboard and mouse mapping system.
-   Accurate performance monitoring and diagnostics.
-   A simple desktop experience that hides the complexity of
    virtualization.

VelDroid will use QEMU as its virtual-machine foundation and Windows
Hypervisor Platform (WHPX) as the preferred hardware-accelerated CPU
execution path when available and compatible. The Android guest will be
based on a legally distributable AOSP-derived x86_64 image. Graphics
acceleration, ARM application compatibility, Google services and
anti-cheat compatibility are separate engineering challenges and must be
validated rather than assumed.

The product must prioritize measured stability and frame pacing over
marketing claims or peak FPS numbers. It must clearly communicate
hardware limitations and never claim that every game will run at maximum
settings on every PC.

## 2. Product vision

**Vision:** Make Android gaming and app use practical on a broad range
of Windows PCs by providing a lightweight, configurable and easy-to-use
emulator with advanced gaming controls.

### 2.1 Product positioning

VelDroid is positioned as a performance-conscious Android emulator with
gaming-focused controls.

Its differentiators are:

1.  Clear performance profiles for different hardware levels.
2.  Automatic hardware assessment and sensible configuration
    recommendations.
3.  A complete visual keyboard and mouse mapping editor.
4.  Transparent reporting of renderer, FPS, resource use and
    compatibility.
5.  A modular architecture that can evolve without coupling the desktop
    UI to the Android guest.

### 2.2 Product principles

-   **Performance with evidence:** Measure CPU, memory, frame time and
    input latency.
-   **Honest compatibility:** Show tested status and known limitations
    for games and applications.
-   **User control:** Automatic recommendations must be overridable.
-   **Safe defaults:** Avoid unsafe host integration and unnecessary
    administrator privileges.
-   **Modularity:** Keep virtualization, graphics, input, Android and
    desktop UI components separate.
-   **Maintainability:** Prefer supported upstream components and
    documented interfaces.

## 3. Goals and non-goals

### 3.1 Goals

-   Support Windows 10 64-bit (version 2004 or later) and Windows 11
    64-bit.
-   Launch and manage a QEMU virtual machine containing Android.
-   Use hardware-assisted CPU virtualization where supported.
-   Provide an installable and updateable desktop application.
-   Install and run supported APK applications.
-   Provide Low, Medium and High configuration presets.
-   Offer customizable CPU, memory, resolution, DPI and FPS settings
    within safe limits.
-   Provide full-featured keyboard and mouse mapping.
-   Support game-specific control profiles.
-   Show measured emulator and host performance information.
-   Support shared folders and clipboard integration with explicit
    permissions.
-   Provide logs, diagnostics and recovery options.

### 3.2 Non-goals for initial release

-   Guaranteeing every Android game or application will work.
-   Guaranteeing compatibility with every anti-cheat system.
-   Bypassing anti-cheat, device integrity or application security
    controls.
-   Bundling Google Play Store or Google Mobile Services without the
    required licensing and certification.
-   Providing a proprietary Android operating system independent of
    AOSP.
-   Supporting macOS or Linux as host operating systems in version 1.0.
-   Cloud gaming or remote rendering.
-   A built-in commercial game store.
-   Guaranteed smooth gaming on a 2 GB RAM host PC.
-   Running multiple demanding Android games simultaneously on low-end
    hardware.

## 4. Target users and use cases

### 4.1 Target user groups

**Low-end PC user** - Has limited RAM or an older CPU/GPU. - Wants to
run lightweight Android apps and compatible games. - Needs conservative
defaults and low overhead.

**Mid-range PC gamer** - Wants a balance of image quality,
responsiveness and resource use. - Uses keyboard and mouse controls. -
Wants game-specific profiles.

**High-end PC gamer** - Wants higher resolutions and refresh rates where
supported. - Wants detailed control over CPU, memory, graphics and input
settings. - May use multiple instances.

**General Android app user** - Wants to run Android apps on Windows. -
Needs APK installation, clipboard and file transfer.

### 4.2 Core user journeys

1.  Install VelDroid and complete first-run hardware checks.
2.  Select or accept a recommended performance profile.
3.  Create and boot the default Android instance.
4.  Install an APK.
5.  Launch an app or game.
6.  Open the keymapping editor and configure controls.
7.  Save the profile for that game.
8.  Monitor performance and adjust settings.
9.  Update VelDroid or recover an instance without losing user data.

## 5. Supported platforms and hardware

### 5.1 Host operating systems

  -----------------------------------------------------------------------
  Platform                            Support target
  ----------------------------------- -----------------------------------
  Windows 10 64-bit, version 2004 or  Targeted
  later                               

  Windows 11 64-bit                   Targeted

  Windows 10 versions before 2004     Unsupported for initial WHPX
                                      baseline

  Windows on ARM                      Not in initial scope

  macOS / Linux                       Not in initial scope
  -----------------------------------------------------------------------

The installer must verify OS version and architecture before
installation.

### 5.2 Hardware requirements

The following are initial engineering targets and must be confirmed
through testing.

  -----------------------------------------------------------------------
  Component               Experimental minimum    Recommended
  ----------------------- ----------------------- -----------------------
  CPU                     64-bit Intel/AMD CPU    Modern 4-core or better
                          with virtualization     CPU
                          support                 

  RAM                     4 GB host RAM for       8--16 GB host RAM
                          limited testing         

  Storage                 10 GB free space        SSD with 20 GB or more
                                                  free

  GPU                     Windows-compatible      Recent Intel, AMD or
                          graphics driver         NVIDIA GPU

  Virtualization          Intel VT-x or AMD-V     Enabled in BIOS/UEFI
                          enabled                 

  Display                 1280×720                1920×1080 or higher
  -----------------------------------------------------------------------

A 4 GB host is an experimental minimum, not a guarantee of smooth
gameplay. A 2 GB host system is not a supported gaming target. Actual
performance depends on CPU generation, GPU, drivers, memory pressure,
storage and the Android application.

### 5.3 Hardware detection requirements

At first launch, VelDroid must detect:

-   CPU vendor, model, core/thread count and virtualization capability.
-   Installed and available physical memory.
-   GPU vendor, model, driver version and supported graphics APIs.
-   Windows version and architecture.
-   Available storage and storage type where detectable.
-   WHPX feature availability.
-   Whether another hypervisor or virtualization configuration may
    affect operation.

The app must explain missing requirements in plain language and provide
safe, actionable guidance.

## 6. Functional requirements

Priority labels: - **P0:** Required for the first usable prototype or
release gate. - **P1:** Required for version 1.0. - **P2:** Planned
post-launch enhancement.

### 6.1 Desktop application and first-run setup

  -----------------------------------------------------------------------
  ID                      Priority                Requirement
  ----------------------- ----------------------- -----------------------
  UI-001                  P0                      Provide a native
                                                  Windows desktop
                                                  application.

  UI-002                  P0                      Provide a first-run
                                                  setup wizard.

  UI-003                  P0                      Show hardware and
                                                  virtualization checks.

  UI-004                  P0                      Recommend Low, Medium
                                                  or High settings.

  UI-005                  P1                      Allow the user to
                                                  change the Android
                                                  image and data
                                                  locations.

  UI-006                  P1                      Provide Home, My Games,
                                                  Keymapping, Performance
                                                  and Settings pages.

  UI-007                  P1                      Show clear error
                                                  messages and
                                                  troubleshooting
                                                  guidance.

  UI-008                  P2                      Support optional
                                                  compact mode and
                                                  additional themes.
  -----------------------------------------------------------------------

The user must not need to operate QEMU commands or manually assemble a
virtual machine.

### 6.2 Virtualization and Android instance management

  -----------------------------------------------------------------------
  ID                      Priority                Requirement
  ----------------------- ----------------------- -----------------------
  VM-001                  P0                      Launch an Android guest
                                                  through QEMU.

  VM-002                  P0                      Use WHPX acceleration
                                                  when available and
                                                  validated.

  VM-003                  P0                      Configure virtual CPU,
                                                  memory, storage,
                                                  display, audio and
                                                  network devices.

  VM-004                  P0                      Start, stop, restart
                                                  and safely shut down an
                                                  instance.

  VM-005                  P0                      Persist Android user
                                                  data between launches.

  VM-006                  P1                      Create, rename and
                                                  delete instances.

  VM-007                  P1                      Clone an instance.

  VM-008                  P1                      Create and restore
                                                  snapshots where
                                                  supported.

  VM-009                  P1                      Recover from an
                                                  interrupted or failed
                                                  boot.

  VM-010                  P2                      Run multiple instances
                                                  concurrently, subject
                                                  to host resource
                                                  limits.
  -----------------------------------------------------------------------

The app must not silently change Windows hypervisor or security
settings. If WHPX is unavailable, it must explain the limitation and
offer only supported alternatives.

### 6.3 Android guest

The Android guest should be derived from AOSP and built for x86_64.

Required capabilities:

-   Android boot and shutdown.
-   Android Runtime (ART).
-   Package Manager.
-   APK installation.
-   Persistent app data.
-   Touch input emulation.
-   Keyboard and mouse input.
-   Network access.
-   Audio output and microphone support where feasible.
-   Guest time synchronization.
-   Clipboard integration.
-   Shared-folder integration.
-   Display rotation and resolution changes.

The Android API level and update policy must be selected during the
technical proof-of-concept phase based on application compatibility,
security support and build feasibility.

### 6.4 Application installation and management

  -----------------------------------------------------------------------
  ID                      Priority                Requirement
  ----------------------- ----------------------- -----------------------
  APP-001                 P0                      Install standard APK
                                                  files.

  APP-002                 P1                      Support split APK
                                                  installation through a
                                                  documented compatible
                                                  installation flow.

  APP-003                 P1                      Show installed apps and
                                                  allow launching them.

  APP-004                 P1                      Allow app uninstall
                                                  through Android or the
                                                  desktop manager.

  APP-005                 P1                      Provide clear errors
                                                  for unsupported package
                                                  formats or
                                                  architectures.

  APP-006                 P2                      Provide optional
                                                  drag-and-drop APK
                                                  installation.
  -----------------------------------------------------------------------

VelDroid must not silently install applications from untrusted sources.
It should explain that users are responsible for the trustworthiness and
licensing of APKs they install.

### 6.5 Performance profiles

VelDroid must provide three presets. Presets are starting
configurations, not fixed restrictions.

#### Low mode

-   Prefer lower default resolution.
-   Use conservative memory allocation.
-   Reduce unnecessary desktop animations and background activity.
-   Avoid expensive visual effects where configurable.
-   Prioritize stable frame pacing.
-   Avoid aggressive automatic resource changes.

#### Medium mode

-   Balance image quality and resource consumption.
-   Use hardware graphics acceleration when validated.
-   Target 60 FPS only where the host, guest and application support it.
-   Allocate CPU and memory based on detected capacity.

#### High mode

-   Offer higher resolutions and graphics quality.
-   Offer 90, 120 or 144 FPS targets only when supported by the full
    rendering path and application.
-   Permit higher CPU and memory allocations within safe host limits.
-   Expose advanced graphics settings.

  ID         Priority   Requirement
  ---------- ---------- -----------------------------------------------------
  PERF-001   P0         Provide Low, Medium and High presets.
  PERF-002   P0         Detect host resources before recommending a preset.
  PERF-003   P0         Prevent unsafe allocations that starve Windows.
  PERF-004   P1         Allow custom CPU and RAM allocation.
  PERF-005   P1         Allow resolution, DPI and FPS configuration.
  PERF-006   P1         Show current and recommended settings.
  PERF-007   P1         Allow the user to restore preset defaults.
  PERF-008   P2         Offer optional per-game optimization profiles.

The optimization engine must not continuously alter settings in ways
that create stutter, data loss or unpredictable behavior.

### 6.6 Graphics and display

Supported resolution presets should include:

-   960×540
-   1280×720
-   1600×900
-   1920×1080
-   2560×1440
-   Custom resolution within validated limits

Display requirements:

-   Windowed and fullscreen modes.
-   Resizable emulator window.
-   Portrait and landscape orientation.
-   DPI configuration.
-   Display scaling.
-   Multi-monitor awareness.
-   Renderer status display.
-   Graceful fallback when a renderer fails.

Candidate graphics technologies to evaluate:

-   QEMU VirtIO GPU.
-   VirGL.
-   gfxstream or another compatible graphics bridge.
-   ANGLE for OpenGL ES translation where suitable.
-   Vulkan only where host, guest and bridge support are demonstrated.
-   Software rendering as a compatibility fallback.

These are candidates, not guaranteed interchangeable components. The
selected graphics path must be proven on supported Windows
configurations before it is treated as a product capability.

**Critical requirement:** WHPX accelerates CPU virtualization; it does
not automatically provide direct host GPU acceleration. VelDroid must
report the actual active graphics renderer and must never label software
rendering as hardware acceleration.

### 6.7 FPS and performance monitoring

The performance dashboard must display measured values where available:

-   Guest display FPS.
-   Frame-time consistency.
-   1% low FPS when reliable measurement is available.
-   Host CPU utilization.
-   Emulator process CPU utilization.
-   Host memory use.
-   Guest memory allocation and usage where available.
-   GPU utilization where measurable.
-   Renderer name and status.
-   Instance uptime.

Unavailable or estimated values must be labelled clearly. The dashboard
must distinguish host metrics from guest metrics.

### 6.8 Keyboard and mouse mapping

This is a core product feature and must be designed as a dedicated
subsystem.

#### Mapping types

  -----------------------------------------------------------------------
  Mapping type                        Behavior
  ----------------------------------- -----------------------------------
  Tap                                 Send a touch at a configured screen
                                      position

  D-pad                               Map directional keys to movement

  Joystick                            Emulate an analog virtual joystick

  Swipe                               Send a directional swipe

  Repeated tap                        Repeat a tap at a configured
                                      interval

  Aim / shooting mode                 Capture mouse movement and
                                      translate it into camera movement

  Fire                                Send a tap from a mouse button

  Zoom                                Map mouse wheel or keys to
                                      pinch/zoom actions

  Tilt                                Emulate device tilt where supported

  Combo                               Trigger multiple mapped actions

  Macro                               Replay a recorded sequence of
                                      supported input events

  Custom                              User-defined supported action
  -----------------------------------------------------------------------

#### Editor requirements

-   Drag-and-drop controls onto a live or representative game screen.
-   Add, move, resize and delete controls.
-   Assign keyboard keys and mouse buttons.
-   Configure hold, toggle and repeat behavior.
-   Configure mouse sensitivity and inversion.
-   Configure swipe distance and duration.
-   Configure joystick size and dead zone.
-   Configure shooting-mode activation and mouse-release hotkeys.
-   Adjust overlay visibility and opacity.
-   Save and load per-game profiles.
-   Import and export profiles.
-   Reset profiles to defaults.
-   Scale normalized coordinates when resolution changes.
-   Detect conflicting key assignments and explain them.
-   Provide a test mode before saving.

#### Default controls

A suggested FPS layout may include WASD for movement, mouse movement for
aim, left click for fire, right click for aim, Space for jump, Shift for
sprint and Ctrl for crouch. Users must be able to change every
assignment.

#### Input architecture requirements

-   Capture keyboard and mouse input through supported Windows APIs,
    including Raw Input where appropriate.
-   Translate mapped events into Android guest input events.
-   Handle focus changes and mouse capture safely.
-   Provide a reliable release/cursor-unlock shortcut.
-   Avoid swallowing input when the emulator is not focused.
-   Keep mapping profiles outside the Android guest so Android updates
    do not erase them.

Macros must be user-configurable and must not be marketed as a way to
bypass game rules or anti-cheat systems. Game-specific automation
restrictions must be respected.

### 6.9 Game profiles and compatibility information

Each game profile may contain:

-   Display name and package identifier.
-   Preferred resolution and FPS target.
-   Suggested performance preset.
-   Keymapping profile.
-   Renderer recommendation, if validated.
-   Known issues.
-   Last tested VelDroid version.
-   Compatibility status.

Compatibility labels:

-   **Tested:** Passed the defined test suite on listed hardware.
-   **Partially tested:** Runs with known limitations.
-   **Unverified:** Not yet tested.
-   **Incompatible:** Known not to work in the tested configuration.

VelDroid must not imply that a game is supported merely because its APK
installs.

### 6.10 File sharing and clipboard

  -----------------------------------------------------------------------
  ID                      Priority                Requirement
  ----------------------- ----------------------- -----------------------
  INT-001                 P1                      Provide user-authorized
                                                  shared folders.

  INT-002                 P1                      Support file transfer
                                                  between Windows and
                                                  Android.

  INT-003                 P1                      Provide clipboard
                                                  synchronization with
                                                  clear permissions.

  INT-004                 P1                      Show transfer progress
                                                  and errors.

  INT-005                 P2                      Support drag-and-drop
                                                  file transfer.
  -----------------------------------------------------------------------

Host folders must not be exposed to Android by default. Users must
explicitly select folders and permissions.

### 6.11 Audio, networking and USB

**Audio** - Provide Android audio output through a supported Windows
audio path. - Handle mute and volume controls. - Support microphone
input only when enabled and technically validated.

**Networking** - Provide guest internet connectivity using a documented
QEMU networking configuration. - Support DNS and DHCP. - Display basic
network diagnostics. - Avoid exposing guest services to the local
network unless explicitly configured.

**USB** - Investigate USB device passthrough for supported devices. -
Clearly show which device is attached to the guest. - Require explicit
user selection. - Safely detach devices. - Do not promise universal USB
compatibility.

### 6.12 Multi-instance manager

Multi-instance management is P1 for the product architecture and may be
delivered after the first stable single-instance release.

Capabilities: - Create, clone, rename and delete instances. - Start,
stop and restart instances. - Configure resources per instance. - Set
display and FPS per instance. - View instance status. - Export and
import supported instance packages. - Warn when total allocations exceed
safe host limits.

The app must not automatically start multiple instances on a
low-resource PC.

### 6.13 Settings

Settings should be grouped into:

-   Performance.
-   Graphics.
-   Display.
-   Input and keymapping.
-   Audio.
-   Network.
-   Storage.
-   Shared folders.
-   Android.
-   Updates.
-   Diagnostics.
-   Privacy.

Every advanced setting should include a concise explanation and a safe
default.

### 6.14 Diagnostics and support

VelDroid must provide:

-   Log collection.
-   Hardware and virtualization report.
-   QEMU launch diagnostics.
-   Android boot diagnostics.
-   Graphics renderer diagnostics.
-   Input subsystem diagnostics.
-   Exportable support bundle.
-   Clear user consent before including personal paths or potentially
    sensitive data.

## 7. User interface and visual design

### 7.1 Design direction

VelDroid should have an original visual identity and must not copy
BlueStacks or LDPlayer layouts.

Recommended direction: - Modern dark interface. - Subtle blue and violet
accents. - Clear typography and spacing. - Restrained animations. -
Accessible contrast. - Responsive desktop layouts. - Low UI resource
overhead.

### 7.2 Main navigation

1.  **Home:** Recent apps, installed games and instance status.
2.  **Game Center:** Optional game discovery area; not required for
    initial prototype.
3.  **My Games:** Installed Android apps and games.
4.  **Keymapping:** Visual control editor.
5.  **Performance:** Live metrics and profile selection.
6.  **Multi-instance:** Android instance manager.
7.  **Settings:** Emulator configuration.
8.  **Help:** Troubleshooting and diagnostics.

### 7.3 First-run wizard

1.  Welcome screen.
2.  Windows and hardware compatibility check.
3.  Virtualization check.
4.  Graphics capability check.
5.  Recommended performance profile.
6.  Android image download or installation.
7.  Instance storage location.
8.  Create first instance.
9.  Boot Android.
10. Short introduction to APK installation and keymapping.

The wizard must provide a clear exit path and preserve completed setup
steps where safe.

## 8. Technical architecture

### 8.1 Architecture overview

VelDroid consists of these major layers:

1.  **Desktop application:** Qt-based user interface.
2.  **Core service:** Instance lifecycle, hardware detection,
    configuration and updates.
3.  **Virtualization manager:** QEMU process orchestration and
    virtual-device configuration.
4.  **Graphics manager:** Renderer discovery, graphics bridge and
    presentation.
5.  **Gaming engine:** Keyboard/mouse capture, mapping, macros and
    profiles.
6.  **Integration services:** File sharing, clipboard, audio, networking
    and USB.
7.  **Android guest:** AOSP-derived x86_64 Android system and VelDroid
    guest utilities.

### 8.2 Recommended technology stack

  -----------------------------------------------------------------------
  Layer                               Technology
  ----------------------------------- -----------------------------------
  Desktop UI                          C++ / Qt 6

  Core service                        C++

  Virtualization                      QEMU

  Windows CPU acceleration            WHPX

  Android guest                       AOSP-derived x86_64 build

  Virtual devices                     QEMU devices and suitable VirtIO
                                      devices

  Graphics                            Validated VirtIO GPU / graphics
                                      bridge

  Input                               C++ and supported Windows input
                                      APIs

  Configuration                       JSON

  Local database                      SQLite

  IPC                                 Windows named pipes or
                                      authenticated local RPC

  Build                               CMake and Ninja

  Tests                               GoogleTest plus integration tests

  Version control                     Git

  Installer                           WiX Toolset or another maintained
                                      Windows installer technology
  -----------------------------------------------------------------------

Python may be used for build utilities, test orchestration and developer
tools. The core runtime should remain native.

### 8.3 Suggested repository structure

``` text
VelDroid/
├── apps/
│   └── desktop/
│       ├── dashboard/
│       ├── game-library/
│       ├── settings/
│       ├── keymapping-editor/
│       └── instance-manager/
├── core/
│   ├── hardware-detection/
│   ├── performance-engine/
│   ├── configuration/
│   ├── process-manager/
│   └── update-manager/
├── virtualization/
│   ├── qemu/
│   ├── whpx/
│   ├── virtual-devices/
│   └── snapshots/
├── graphics/
│   ├── renderer-manager/
│   ├── virtio-gpu/
│   ├── graphics-bridge/
│   └── fps-monitor/
├── gaming/
│   ├── input-engine/
│   ├── keymapping/
│   ├── mouse-control/
│   ├── macro-recorder/
│   └── game-profiles/
├── integration/
│   ├── file-sharing/
│   ├── clipboard/
│   ├── audio/
│   ├── networking/
│   └── usb/
├── android/
│   ├── guest-image/
│   ├── guest-services/
│   └── android-build/
├── installer/
├── tests/
├── tools/
└── docs/
```

### 8.4 QEMU and WHPX lifecycle

1.  Detect CPU virtualization capability.
2.  Detect WHPX availability and required Windows features.
3.  Validate the QEMU build and supported accelerator.
4.  Generate a VM configuration from the selected instance profile.
5.  Validate memory, CPU and storage allocations.
6.  Launch QEMU with WHPX when available.
7.  Connect the desktop application to the VM through a restricted local
    control channel.
8.  Monitor process health and guest status.
9.  Shut down Android gracefully before terminating QEMU.
10. Record diagnostic information on failure.

The application must never silently disable Hyper-V, VBS, Credential
Guard, Memory Integrity or Windows security features to make the
emulator work.

### 8.5 Graphics architecture

Graphics must be treated as a separate engineering subsystem.

Proposed pipeline:

**Windows GPU driver → host graphics bridge → QEMU virtual GPU → Android
guest graphics stack → Android application**

Candidate technologies include VirtIO GPU, VirGL, gfxstream and ANGLE.
The proof-of-concept must establish which combinations can be built,
legally distributed and operated reliably on Windows.

Requirements: - Identify the actual active renderer. - Distinguish
hardware and software rendering. - Detect unsupported graphics APIs. -
Provide a safe fallback. - Log graphics initialization failures. -
Benchmark rendering latency and frame pacing.

### 8.6 Input architecture

**Windows input → focus and capture manager → mapping engine →
coordinate/action translator → Android guest input**

The mapping engine must: - Store coordinates in normalized guest-screen
units. - Recalculate positions after resolution changes. - Support key
and mouse bindings. - Handle simultaneous inputs. - Prevent stuck keys
after focus loss. - Release mouse capture using a configurable
shortcut. - Maintain separate profiles per game and instance.

### 8.7 IPC and service boundaries

The desktop application and privileged service must communicate through
authenticated local IPC.

-   Validate all IPC requests.
-   Restrict access to the current user and authorized service
    identities.
-   Avoid arbitrary command execution through IPC.
-   Use structured messages with versioned schemas.
-   Apply timeouts and cancellation.
-   Log service errors without recording secrets.

The UI should not require administrator privileges for ordinary use.
Privileged operations must be limited to installation, driver/component
setup and other explicitly justified tasks.

## 9. Data model and configuration

### 9.1 Instance configuration

Each instance should store:

-   Unique instance ID.
-   Display name.
-   Android image version.
-   CPU allocation.
-   RAM allocation.
-   Disk image path and size.
-   Resolution and DPI.
-   FPS target.
-   Renderer preference.
-   Audio and network preferences.
-   Shared-folder permissions.
-   Snapshot metadata.

### 9.2 Game profile

Each game profile should store:

-   Package identifier.
-   Display name.
-   Preferred performance preset.
-   Resolution and FPS target.
-   Keymapping profile reference.
-   Known compatibility notes.
-   Profile schema version.

### 9.3 Example keymapping configuration

``` json
{
  "schema_version": 1,
  "game_id": "com.example.game",
  "profile_name": "default",
  "shooting_mode": {
    "enabled": true,
    "activation_key": "F1",
    "release_key": "ESC",
    "sensitivity": 0.65
  },
  "controls": [
    {
      "id": "movement",
      "type": "dpad",
      "keys": {
        "up": "W",
        "down": "S",
        "left": "A",
        "right": "D"
      },
      "x": 0.15,
      "y": 0.78
    },
    {
      "id": "jump",
      "type": "tap",
      "key": "SPACE",
      "x": 0.82,
      "y": 0.84
    }
  ]
}
```

All configuration files must be validated against a schema and migrated
safely when formats change.

## 10. Installation, directories and updates

### 10.1 Suggested directory layout

``` text
C:\Program Files\VelDroid\
    VelDroid.exe
    VelDroidService.exe
    Core\
    QEMU\
    Graphics\
    Resources\

C:\ProgramData\VelDroid\
    Android\
    Instances\
    Drivers\
    Updates\
    Logs\
    Cache\

%LOCALAPPDATA%\VelDroid\
    Settings\
    Keymaps\
    GameProfiles\
```

The actual installation paths must be configurable where practical. User
data must be separate from application binaries.

### 10.2 Installer requirements

-   Verify supported Windows version and architecture.
-   Verify disk space.
-   Check virtualization prerequisites.
-   Install signed application binaries.
-   Install or provision required components.
-   Download or install the Android guest image.
-   Verify downloaded files using cryptographic hashes and signatures
    where available.
-   Create required directories.
-   Register the service only when needed.
-   Create shortcuts.
-   Verify the installation.
-   Provide clean uninstall options.

Uninstall must clearly explain whether Android instances and user data
will be retained or deleted.

### 10.3 Update system

Release channels: - Stable. - Beta. - Developer.

Update requirements: - Verify package signatures. - Verify download
integrity. - Keep user data separate. - Support rollback after failed
application updates. - Avoid replacing a running QEMU or Android image
unsafely. - Show release notes and update status. - Allow users to
choose update channels.

## 11. Security, privacy and licensing

### 11.1 Security

-   Run the desktop UI as a standard user.
-   Minimize privileged service functionality.
-   Validate IPC and configuration input.
-   Verify downloaded images and updates.
-   Keep guest and host access isolated by default.
-   Require explicit shared-folder permissions.
-   Require explicit USB passthrough selection.
-   Do not disable Windows security features automatically.
-   Do not bundle unsigned drivers.
-   Provide a way to remove guest data securely.
-   Protect logs and diagnostic bundles from accidental disclosure.

### 11.2 Privacy

-   Do not collect telemetry by default unless a clearly disclosed and
    consent-based policy is adopted.
-   Explain what diagnostic data contains.
-   Obtain consent before sending diagnostic reports.
-   Avoid collecting application content, passwords or personal files.
-   Provide local log deletion controls.

### 11.3 Licensing and distribution

Before release, perform a component-by-component license review
covering: - QEMU and linked dependencies. - AOSP and Android guest
components. - VirtIO drivers and graphics components. - ANGLE or other
graphics translation libraries. - ARM translation components. -
Installer and update dependencies.

Google Play Store and Google Mobile Services must not be bundled or
represented as officially supported without the appropriate Google
licensing, certification and distribution permissions.

ARM translation must use a legally distributable implementation. QEMU
CPU virtualization does not itself translate ARM Android application
binaries into x86_64 binaries.

Anti-cheat and device integrity mechanisms must not be bypassed.
Compatibility with protected games must be tested and reported honestly.

## 12. Performance targets and measurement

The following are initial engineering targets, not guaranteed product
claims. They must be evaluated on a documented reference test system.

  -----------------------------------------------------------------------
  Metric                              Initial target
  ----------------------------------- -----------------------------------
  Desktop idle CPU                    Below 2% on a defined reference PC

  Desktop idle RAM                    Below 200 MB, excluding Android
                                      guest and shared graphics
                                      allocations

  Android boot time                   Under 30 seconds on reference SSD
                                      hardware

  Input latency                       Target below 50 ms in a defined
                                      reference test

  Crash-free sessions                 At least 99% across release test
                                      sessions

  Frame pacing                        Minimize long frame-time spikes

  Recovery                            Recover or provide actionable
                                      diagnostics after a failed boot
  -----------------------------------------------------------------------

### 12.1 Benchmark methodology

Every performance result must record: - Host CPU and GPU. - Driver
versions. - Host RAM. - Windows build. - Android image version. - QEMU
version and accelerator. - Renderer and graphics bridge. - Game/app
version. - Resolution and FPS cap. - Test duration. - Average FPS, 1%
low FPS and frame-time distribution where available. - CPU, GPU and
memory usage.

Do not compare results from different machines without documenting the
hardware and configuration.

## 13. Compatibility and quality assurance

### 13.1 Hardware test matrix

Test at minimum: - 4 GB, 8 GB, 16 GB and 32 GB host RAM
configurations. - Intel integrated graphics. - AMD integrated
graphics. - NVIDIA dedicated graphics. - AMD dedicated graphics. -
Different CPU generations. - Windows 10 and Windows 11. - SSD and HDD
configurations where practical.

### 13.2 Functional test matrix

-   Clean installation and uninstallation.
-   First-run wizard.
-   Hardware detection.
-   WHPX detection.
-   Android boot and shutdown.
-   APK installation and removal.
-   App launch and persistence.
-   Graphics initialization and fallback.
-   Resolution changes.
-   Fullscreen and windowed mode.
-   Keyboard and mouse mapping.
-   Focus loss and mouse release.
-   Macro recording and playback.
-   Audio.
-   Network.
-   Shared folders.
-   Clipboard.
-   USB passthrough where supported.
-   Snapshots and recovery.
-   Updates and rollback.
-   Windows sleep and wake.
-   Multi-instance resource limits.

### 13.3 Game compatibility programme

Begin with a small representative set of games: - First-person
shooters. - Battle royale games. - MOBA games. - Racing games. - Casual
games.

For every tested title, record installation, launch, graphics, input,
performance, stability and known restrictions. Do not claim universal
compatibility.

## 14. Roadmap and milestones

### Milestone 1 --- Technical proof of concept

**Goal:** Prove the core technical stack before building the full
product UI.

Deliverables: - Build or obtain a legally distributable AOSP-derived
x86_64 guest image. - Build a compatible QEMU configuration for
Windows. - Boot Android under QEMU. - Validate WHPX acceleration. -
Display Android output in a Windows window. - Verify keyboard and mouse
interaction. - Verify basic networking. - Install and launch a test
APK. - Record CPU, RAM and renderer status.

**Exit criteria:** A repeatable Android boot on supported Windows
hardware with documented virtualization and graphics behavior.

### Milestone 2 --- Core emulator engine

Deliverables: - QEMU process manager. - Instance configuration. - CPU
and RAM allocation. - Virtual disk management. - Start, stop and
restart. - Guest status monitoring. - Persistent user data. - Logging
and error reporting.

**Exit criteria:** The Android guest can be managed reliably without
manually running QEMU commands.

### Milestone 3 --- Graphics and performance

Deliverables: - Validated graphics bridge. - Renderer detection. -
Hardware/software rendering status. - Resolution and FPS
configuration. - Low, Medium and High presets. - Performance metrics. -
Benchmark suite.

**Exit criteria:** Measurable rendering and stable operation on the
target GPU matrix.

### Milestone 4 --- Gaming input

Deliverables: - Keyboard and mouse capture. - Tap, D-pad, joystick and
swipe controls. - Shooting mode. - Mouse sensitivity. - Visual
keymapping editor. - Per-game profiles. - Profile import/export. - Input
regression tests.

**Exit criteria:** Users can configure and use the core control types in
tested games.

### Milestone 5 --- Desktop product

Deliverables: - Dashboard. - My Games. - Settings. - Performance page. -
First-run wizard. - APK installation flow. - Help and diagnostics.

**Exit criteria:** A user can install, configure and operate VelDroid
without developer tools.

### Milestone 6 --- Integration and compatibility

Deliverables: - Shared folders. - Clipboard. - Audio. - Networking
diagnostics. - USB investigation and supported passthrough. - ARM
compatibility evaluation. - Game compatibility reports. - Recovery flow.

**Exit criteria:** The defined compatibility matrix passes or has
documented limitations.

### Milestone 7 --- Release candidate

Deliverables: - Installer and uninstaller. - Signed binaries. - Update
mechanism. - Rollback. - Privacy and license review. - Security
review. - Hardware regression tests. - User documentation.

**Exit criteria:** Release checklist passes and no unresolved critical
security or data-loss defects remain.

## 15. Release acceptance criteria

VelDroid 1.0 may be released only when:

-   [ ] Installs on supported Windows 10 and Windows 11 systems.
-   [ ] Detects unsupported host configurations.
-   [ ] Boots the Android guest through QEMU.
-   [ ] Uses WHPX where available and validated.
-   [ ] Reports the actual active graphics renderer.
-   [ ] Provides a usable graphics fallback.
-   [ ] Supports APK installation and launch.
-   [ ] Provides Low, Medium and High profiles.
-   [ ] Provides custom CPU, RAM, resolution and FPS settings.
-   [ ] Includes a visual keyboard and mouse mapping editor.
-   [ ] Supports shooting mode and mouse release.
-   [ ] Saves per-game control profiles.
-   [ ] Displays measured performance metrics accurately.
-   [ ] Supports user-authorized file sharing and clipboard integration.
-   [ ] Provides logs and actionable diagnostics.
-   [ ] Recovers from failed Android boots without silently deleting
    data.
-   [ ] Has a tested installer, updater and uninstaller.
-   [ ] Passes the release hardware and functional test matrix.
-   [ ] Completes licensing, privacy and security reviews.

## 16. Risks and mitigation

  -----------------------------------------------------------------------
  Risk                    Impact                  Mitigation
  ----------------------- ----------------------- -----------------------
  Windows GPU             High                    Prove graphics bridge
  virtualization                                  early; maintain
  limitations                                     fallback

  ARM-only applications   High                    Evaluate licensed
                                                  translation technology

  Anti-cheat              High                    Test titles
  incompatibility                                 individually; never
                                                  bypass protections

  WHPX unavailable or     High                    Detect and explain;
  conflicting                                     avoid destructive
                                                  system changes

  High guest memory use   High                    Profile allocation and
                                                  background services

  Android guest driver    High                    Pin known-good guest
  instability                                     builds and test
                                                  upgrades

  Input mapping           Medium                  Build repeatable input
  inconsistencies                                 tests and game profiles

  Licensing restrictions  High                    Audit all components
                                                  before distribution

  Failed updates          Medium                  Keep user data separate
                                                  and support rollback

  Low-end hardware        High                    Publish tested hardware
  variability                                     profiles and honest
                                                  requirements
  -----------------------------------------------------------------------

## 17. Open technical decisions

These decisions must be resolved during the proof-of-concept phase
rather than assumed in advance:

1.  Which AOSP release and Android API level provide the best balance of
    security and app compatibility?
2.  Which Windows QEMU build and WHPX configuration are stable across
    the supported OS matrix?
3.  Which graphics bridge provides reliable hardware acceleration on
    Intel, AMD and NVIDIA GPUs?
4.  Which Android guest drivers are available and maintainable?
5.  Which ARM translation solution can legally be redistributed?
6.  What is the supported Google services strategy, if any?
7.  Which USB passthrough devices are practical to support?
8.  What are the minimum supported host CPU and GPU generations?

## 18. Official technical references

-   [QEMU system emulation
    documentation](https://www.qemu.org/docs/master/system/)
-   [QEMU Windows Hypervisor Platform
    documentation](https://www.qemu.org/docs/master/system/whpx.html)
-   [Microsoft Windows Hypervisor
    Platform](https://learn.microsoft.com/en-us/virtualization/api/)
-   [Android Open Source Project](https://source.android.com/)
-   [Android Emulator hardware
    acceleration](https://developer.android.com/studio/run/emulator-acceleration)
-   [ANGLE project](https://angleproject.org/)
-   [VirtIO
    specifications](https://www.oasis-open.org/committees/virtio/)

## 19. Final product definition

VelDroid is a custom Windows Android emulator built around QEMU and an
AOSP-derived Android guest. Its defining features are low-overhead
configuration, transparent performance management and comprehensive
keyboard and mouse mapping.

The first engineering priority is not the dashboard or branding. It is a
working, repeatable Windows prototype that boots Android through QEMU,
uses validated CPU acceleration, displays Android through a proven
graphics path, accepts input and runs a test APK.

Once that foundation is proven, the team can build the performance
engine, gaming controls, desktop experience, compatibility programme and
release installer around it.

**Product name:** VelDroid\
**Product promise:** Android gaming, configured around your PC.
