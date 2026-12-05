# Keymap profile format v1

Keymap profiles are stored outside the Android guest so system updates cannot
erase them. All positions are normalized to the guest screen, which makes a
profile portable across resolutions.

## Document

```json
{
  "schema_version": 1,
  "game_id": "com.example.game",
  "profile_name": "default",
  "shooting_mode": {
    "enabled": true,
    "activation_key": "F1",
    "release_key": "ESC",
    "sensitivity": 0.65,
    "invert_y": false
  },
  "controls": [
    {
      "id": "movement",
      "type": "dpad",
      "x": 0.15,
      "y": 0.78,
      "size": { "w": 0.22, "h": 0.22 },
      "keys": { "up": "W", "down": "S", "left": "A", "right": "D" },
      "repeat_interval_ms": 100,
      "sensitivity": 1.0,
      "dead_zone": 0.1
    }
  ]
}
```

## Field rules

| Field | Rule |
| --- | --- |
| `schema_version` | Required. Missing or newer than the build is rejected. |
| `game_id` | Android package id. A missing value disables auto-matching. |
| `profile_name` | Required, non-empty. |
| `x`, `y` | Normalized position in `[0, 1]`, origin top-left. |
| `size.w`, `size.h` | Normalized size in `(0, 1]`. |
| `keys` | Role → key name map. Roles: `primary`, `secondary`, `up`, `down`, `left`, `right`. |
| `repeat_interval_ms` | Minimum 16 ms (one frame at 60 FPS). |
| `dead_zone` | Joystick only, `0..0.9`. |

Coordinates are validated, not clamped. A profile with out-of-range values is
rejected with an explanation so a broken import is never silently "fixed".

## Accepted legacy forms

The PRD example used two shorter forms. Both are accepted on import:

```json
{ "id": "jump", "type": "tap", "key": "SPACE", "x": 0.82, "y": 0.84 }
```

- `"key": "SPACE"` becomes `keys.primary`.
- `"keys": ["SPACE", "MOUSE_LEFT"]` becomes `primary`/`secondary`.

The exporter always writes the canonical `keys` object form.

## Key names

- Single characters are uppercase: `W`, `A`, `R`, `1`.
- Named keys are uppercase words: `SPACE`, `SHIFT`, `CTRL`, `ALT`, `TAB`,
  `ENTER`, `ESC`, `BACKSPACE`, `CAPSLOCK`, `INSERT`, `DELETE`, `HOME`, `END`,
  `PAGEUP`, `PAGEDOWN`, `UP`, `DOWN`, `LEFT`, `RIGHT`, `F1`-`F24`.
- Numpad keys are distinct: `NUMPAD0`-`NUMPAD9`, `NUMPAD_ADD`, `NUMPAD_SUBTRACT`,
  `NUMPAD_MULTIPLY`, `NUMPAD_DIVIDE`, `NUMPAD_DECIMAL`, `NUMPAD_SEPARATOR`.
- Locks: `NUMLOCK`, `SCROLLLOCK`.
- Mouse buttons: `MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`, `MOUSE_X1`,
  `MOUSE_X2`.
- Mouse wheel: `WHEEL_UP`, `WHEEL_DOWN`.

The Windows input layer maps these names to virtual-key codes; the schema itself
is platform independent.

## Conflicts

Two controls binding the same key is a validation warning, not an error, because
a user may intentionally layer controls. The editor must show every conflict,
naming the controls and roles involved. Shooting mode's activation and release
keys participate in conflict detection and must differ from each other.

## Compatibility

- v1 readers accept documents without optional fields.
- Unknown fields are ignored.
- New fields require a schema version bump and a migration function.
- Profiles exported by a newer build must not be silently downgraded.

## Test fixtures

`tests/test_keymap_profile.cpp` contains the PRD example verbatim and asserts
that it parses, validates, round-trips and scales to pixels correctly.
