# Keymap editor model

`gaming/include/veldroid/gaming/keymap_editor.hpp` is the platform-independent
draft behind the visual keymap editor (issue #16). It owns no Qt object and
touches no file, so it is unit tested on Windows and Linux in the normal CI
build. The Qt page is expected to hold one `KeymapEditor` per game, draw
`profile().controls`, call these methods from drag/resize/forms, and persist
`export_json()` only when `validation().ok()`.

## Operations

- `add_control(type, position, id)`: appends a control with a type-specific
  default size and an optional explicit id. An empty id is generated from the
  type (`tap`, `tap-2`, ...). The new control becomes selected.
- `move_control` / `resize_control`: set the normalized centre and size.
  Coordinates are clamped to the screen instead of rejected, so a drag at an
  edge cannot corrupt a profile. Sizes clamp to `0.01..1`. Consecutive moves of
  one control, and consecutive resizes of one control, collapse into a single
  undo step; changing control or operation starts a new step.
- `delete_control` / `delete_selected`: remove a control and clear the
  selection when it pointed at the deleted control.
- `set_control_type`: changes the type in place; the binding map is untouched.
- `assign_key(id, role, key)`: trims and uppercases the name, accepts the
  canonical keymap vocabulary only, and treats an empty name as "clear this
  role". Unknown roles and malformed names are rejected without changing state.
- `set_control_options`: repeat interval (>= 16 ms), sensitivity (> 0) and dead
  zone (0..0.9), applied together and rejected as a unit.
- `set_shooting_mode`: normalizes activation/release keys and rejects an enabled
  mode without an activation key or with a non-positive sensitivity.
- `reset_to_defaults(game_id)`: replaces the draft with `default_fps_layout`;
  undoable.
- `import_json` / `export_json`: schema-1 documents through the existing
  parser/serializer. Import only replaces the draft when parsing *and*
  validation succeed; the error string is filled in both cases.
- `undo` / `redo` / `mark_saved` / `dirty` / `revert_to_saved`: bounded history
  (100 entries), dirty tracking against the last save, and a revert that is
  itself undoable.

Every operation returns an `EditorChange` with `applied`, a
`core::ValidationReport` for the resulting or attempted profile, and
`conflicts` copied verbatim from `find_key_conflicts`. The UI must render those
strings instead of re-deriving conflict text.

## Duplicate keys

Duplicate assignments are intentionally **allowed and surfaced**, matching
`docs/keymapping-format.md`: layering two controls on one key is a real user
choice. The editor reports `keymap.conflict` warnings plus the conflict
sentences; it does not silently drop a binding. If the product later decides to
hard-reject duplicates, that is a policy change in `validate()`, not in the
editor.

## Limits

- No Qt binding, no render surface and no test-mode preview exist yet, so the
  editor is not reachable from the desktop UI.
- Per-game persistence uses whatever the shell passes to `import_json`/file
  output; there is no keymap file store in this layer yet.
- `dirty()` compares serialized profiles, so a semantically irrelevant
  reformat is treated as a change.
