# Integration services

Planned host/guest bridges from PRD section 6.10 and 6.11. None are implemented.

| Area | Status | Notes |
| --- | --- | --- |
| File sharing | Planned (M6) | User selects folders; nothing shared by default |
| Clipboard | Planned (M6) | Explicit permission, opt-out at any time |
| Audio | Partly planned | QEMU HDA arguments exist in the launch planner |
| Networking | Partly planned | User-mode networking only; no LAN exposure by default |
| USB | Investigated (M6) | Explicit device selection, safe detach, no universal promise |

## Rules

- No implicit host exposure. Every bridge requires explicit, revocable consent.
- Transfers show progress and explain failures.
- Guest services are not reachable from the LAN unless the user opts in.
- Clipboard contents are never logged.
- Bridges that need guest cooperation extend the control channel in
  `protocol/`, which means a protocol version bump and a security review. The v1
  channel deliberately has no file, clipboard or command messages.

Code will arrive as small libraries (`veldroid_integration_<area>`) that the core
service composes; the desktop UI must not touch host device APIs directly.
