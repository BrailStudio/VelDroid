# Input capture and focus safety

**Status:** portable state machine and Windows Raw Input adapter implemented and
unit tested. The adapter compiles on the Windows CI job, but no window, render
surface or emulator exists yet, so **OS-level capture has not been exercised**.
The manual test in issue #14 remains open.

## Layers

```
WM_INPUT (raw keyboard/mouse)
        |
        v
Win32RawInput            translates virtual keys, buttons and deltas
        |
        v
InputCaptureManager      focus/capture policy, shortcut, stuck-key release
        |
        v
InputStateTracker        ordered KeyDown/KeyUp actions
        |
        v
mapping / guest transport (not implemented yet)
```

All policy lives in `InputCaptureManager`
(`gaming/include/veldroid/gaming/input_capture.hpp`), so it is tested on every
platform. `Win32RawInput` (`win32_raw_input.hpp`) is a thin, Windows-only shell.

## Rules

| Rule | Behaviour |
| --- | --- |
| Focus required | Every input method returns "not forwarded" while the surface is not focused. |
| Explicit capture | Mouse movement is translated only after `request_mouse_capture()`. Focus gain never restores capture. |
| Background safety | Capture cannot be granted while unfocused, so VelDroid cannot steal input from another application. |
| Focus loss | Releases capture and emits `KeyUp` for every held key. Repeated calls are harmless. |
| Release shortcut | Default `Ctrl+Alt+Esc`, configurable. Frees the cursor and releases every held key. |
| Exact modifiers | An extra held modifier means the shortcut does not fire, so an in-game chord cannot unlock the cursor by accident. |
| System keys | Alt+Tab and the Windows key are not intercepted. The OS performs the switch; the resulting focus loss runs the release path. |
| Auto-repeat | Held keys do not emit duplicate `KeyDown` actions. |
| Unknown keys | `logical_key_name()` returns an empty string and the event is dropped. No binding is guessed. |

Keyboard and mouse buttons are forwarded while focused even when the cursor is
free, because a game may bind them without mouse look. Only relative mouse
movement requires capture.

## Key names

`logical_key_name()` maps Windows virtual-key codes to the canonical names in
`docs/keymapping-format.md`:

- letters and digits: `A`-`Z`, `0`-`9`;
- named keys: `SPACE`, `SHIFT`, `CTRL`, `ALT`, `TAB`, `ENTER`, `ESC`,
  `BACKSPACE`, `CAPSLOCK`, `INSERT`, `DELETE`, `HOME`, `END`, `PAGEUP`,
  `PAGEDOWN`, arrow names and `F1`-`F24`;
- numpad: `NUMPAD0`-`NUMPAD9`, `NUMPAD_ADD`, `NUMPAD_SUBTRACT`,
  `NUMPAD_MULTIPLY`, `NUMPAD_DIVIDE`, `NUMPAD_DECIMAL`, `NUMPAD_SEPARATOR`;
- locks: `NUMLOCK`, `SCROLLLOCK`;
- punctuation: the character itself;
- mouse buttons: `MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`, `MOUSE_X1`,
  `MOUSE_X2`.

The schema stays platform independent. The Windows layer owns virtual-key codes;
profiles only ever store these names.

## Raw Input registration

`Win32RawInput::attach()` registers the generic-desktop keyboard and mouse usage
pages with `dwFlags = 0`. It deliberately does **not** use:

- `RIDEV_INPUTSINK`: that would deliver input while another application has
  focus, which the PRD forbids;
- `RIDEV_NOLEGACY`, `RIDEV_CAPTUREMOUSE` or `RIDEV_APPKEYS`: those can suppress
  system key combinations;
- `SetCapture` or a keyboard hook: both make it easy to swallow input.

`WM_INPUT` is still passed to `DefWindowProc`. The adapter never consumes an OS
event; its return value only tells the caller whether the event should continue
to the mapping layer.

Absolute pointing devices (tablets, some remote sessions) report positions instead
of deltas. The first sample establishes the origin; later samples are subtracted.
The origin resets on focus loss and detach.

## Cursor restoration

While captured, the adapter clips the cursor to the client rectangle and hides it.
The cursor is restored on:

- the release shortcut;
- focus loss;
- a host release request;
- `detach()` and destruction.

`ShowCursor` is a per-thread display counter, so the adapter makes exactly one
hide call and one restore call rather than checking the counter.

Known limits:

- moving or resizing the window does not re-clip the cursor yet;
- the Qt shell has no native render surface and does not call the adapter;
- attribute tests cannot run in headless CI, so double-click, client-to-screen
  mapping and multi-monitor behaviour are unverified on real hardware.

## Tests

`tests/test_input_capture.cpp` covers:

- key-name mapping for letters, digits, function keys, modifiers, navigation,
  numpad, punctuation and unknown codes;
- mouse-button names;
- shortcut matching, including extra/missing modifiers and case normalisation;
- capture refusal while unfocused, no automatic recapture, focus-loss release,
  repeated focus loss;
- shortcut release, auto-repeat of the shortcut, host release and reason names;
- keyboard forwarding with a free cursor;
- mouse movement gating, buttons and wheel.

These are policy tests, not proof that Windows delivers the messages correctly.

## Issue #14 mapping

- [x] Raw Input used for mouse movement; keyboard events mapped to stable logical
  names - adapter and mapping implemented; real delivery untested.
- [x] Input only captured while the emulator surface is focused - enforced by the
  state machine and tested.
- [x] Release shortcut frees the cursor immediately - policy tested; Win32 cursor
  restore compiles but needs a manual test.
- [x] Focus loss releases every held key (`InputStateTracker::focus_lost`) -
  implemented and tested.
- [x] Alt+Tab and Windows key behave normally - no interception flags, no hooks,
  no `SetCapture`; verified by inspection, not by a real key chord.
- [x] Automated test for the state machine; manual test for OS-level capture -
  automated tests exist; the manual OS test has not been performed.
