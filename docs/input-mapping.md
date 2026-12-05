# Touch mapping and injection

`veldroid_gaming` turns a keymap profile into deterministic touch samples for the
guest. The implementation is `gaming/src/touch_mapper.cpp`; the public contract is
`gaming/include/veldroid/gaming/touch_mapper.hpp`.

The mapper is a pure host-side state machine. It does not read a clock, sleep,
spawn a thread or talk to QEMU. The caller supplies a monotonic millisecond
timestamp to every call, which makes gesture timing reproducible in tests and
lets the platform input layer own frame pacing.

This layer is unit tested. It has **not** been validated against a running
Android guest: there is no guest agent and no verified touch chardev or
virtio-input path yet. End-to-end latency and in-game behaviour are therefore
unmeasured, not "good".

## Coordinates

A profile stores control positions and sizes normalized to the guest screen,
with `(0,0)` at the top-left and `(1,1)` at the bottom-right. The mapper
converts a normalized position to guest pixels with:

```
pixel = round(normalized * (extent - 1))
```

`extent` is the current guest width or height. A non-positive extent is clamped
to one pixel so a bad resolution cannot produce negative or giant coordinates.
`set_resolution` updates the extent and immediately returns `Move` events for
every held pointer, so a rotation or resize cannot leave a finger at stale
pixels. It returns nothing when the resolution change does not move any pointer.

## Pointer pool

Pointer ids are small integers allocated from the lowest free slot, bounded by
`TouchMapperPolicy::max_pointers` (10 by default). A press that finds no free
slot is dropped, never queued: silently delaying a touch would make input feel
worse than ignoring it. Ids are reused after release.

`release_all` lifts every pointer and clears pressed keys, D-pad and joystick
state, pending swipes and shooting mode. The platform layer must call it on
focus loss, capture release and session end so the guest cannot keep a stuck
finger.

Every event carries `control_id`, the id of the profile control that produced
it, for overlay highlighting and diagnostics. It is not part of a wire format.

## Control conventions

The keymap schema v1 has no dedicated gesture fields, so the mapper uses the
following documented conventions. They are intentionally simple and are expected
to grow explicit fields later.

| Control type | Activation | Behaviour |
| --- | --- | --- |
| `tap` | `primary` key down | Hold one touch at the control position until key up. |
| `fire` | `primary` key down | Same as `tap`; held fire is a continuous press. |
| `aim` | `primary` key down | Same as `tap`; shooting mode drives its own aim touch. |
| `repeated_tap` | `primary` key down | Hold a touch and emit `Up`/`Down` pulses every `repeat_interval_ms`, measured from absolute time. |
| `dpad` | `up`/`down`/`left`/`right` keys | Combine held directions into one touch inside the control radius. Releasing every direction lifts it; a diagonal is normalized so it cannot exceed the radius. |
| `joystick` | `primary` key down | Hold a touch at the centre. Mouse motion while held moves the stick, honours `dead_zone`, applies `sensitivity` and is clamped to the control radius. The most recently activated joystick receives motion. |
| `swipe` | directional binding | Script a `Down` at the start edge, a `Move` to the opposite edge after the policy duration, and an `Up` one frame later. |
| `shooting_mode` | profile `activation_key` | Create a dedicated aim touch at the first `aim` control (or screen centre), route mouse motion to it with profile sensitivity and optional Y inversion. The `release_key` or releasing the activation key ends the mode. |

A few details matter:

- Repeated taps schedule from absolute time. A single late `tick(350)` and
  fourteen 10 ms ticks produce the same number of pulses. A long host stall is
  capped at `max_repeat_pulses_per_tick` (8 by default) and then resynchronised,
  so a frozen window cannot cause an unbounded burst.
- Mouse motion goes to shooting mode first. If it is not active, it goes to the
  most recently activated joystick. Otherwise it is ignored.
- A swipe direction is taken from the binding role: `up`, `down`, `left`,
  `right`, or `primary` (treated as up). The travel distance is the control
  `size` multiplied by `swipe_distance_scale`. The start and end points are
  clamped to the screen.
- Releasing the swipe key does not cancel a swipe already in flight; the scripted
  gesture completes. `release_all` does cancel it.
- Key names are case-sensitive. The platform input layer is responsible for
  normalising scancodes to the names stored in the profile.

## Not implemented

These control types are parsed and validated by the profile schema but the
mapper ignores them rather than approximating a gesture:

- `zoom`
- `tilt`
- `combo`
- `macro`
- `custom`

Multi-finger chords beyond independent controls are not modelled. There is no
gesture recorder. There is no guest transport in this repository. ADR 0008
already selects the virtio-serial guest control channel (never `adb` or QMP
`input-send-event`) for injected input in a later protocol version, but batch
encoding and multi-touch semantics are not frozen. A future virtualization layer
must encode these `TouchEvent` samples for that channel and then measure real
latency on a booting guest.

## Tests

`tests/test_touch_mapper.cpp` covers:

- pixel scaling and clamping, including a non-positive resolution
- tap down/up ordering, timestamp propagation and pointer reuse
- auto-repeat suppression and unknown keys
- D-pad single, diagonal and partial release
- simultaneous movement and tap pointers
- resolution changes with held touches
- repeated-tap timing independent of tick rate and stall capping
- joystick dead zone, sensitivity and radius clamping
- shooting-mode aim routing, inversion, precedence and re-engagement
- swipe script, late-tick completion and release semantics
- `release_all` and the bounded pointer pool
- ignored control types
