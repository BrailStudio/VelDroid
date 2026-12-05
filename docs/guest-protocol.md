# Guest control protocol v1

**Status:** schema, host-side codec, session state machine and byte-stream binder
implemented; no guest agent exists yet. This document is the contract the guest
agent must implement.

The channel carries lifecycle and health information between the VelDroid host
service and the Android guest. Input injection will be added in a later version
on the same channel (ADR 0008). It deliberately contains no command execution,
no file access and no clipboard payloads.

## Wire format

```
+----------------+--------------------------------------+
| 4-byte length  |  UTF-8 JSON envelope (length bytes)  |
| big-endian     |  at most 64 KiB                      |
+----------------+--------------------------------------+
```

- The length covers the JSON body only, not the header.
- A frame with length `0` is invalid.
- Declared lengths above 64 KiB are invalid.
- Frames may be split across reads or coalesced in one read; the decoder is
  incremental.

## Envelope

```json
{
  "protocol_version": 1,
  "type": "boot_state",
  "sequence": 12,
  "payload": {
    "stage": "ready",
    "detail": "boot completed"
  }
}
```

| Field | Type | Rules |
| --- | --- | --- |
| `protocol_version` | integer | Must equal `1`. Anything else is rejected. |
| `type` | string | One of `hello`, `boot_state`, `health`, `ack`. Unknown types are rejected. |
| `sequence` | unsigned integer | Monotonic per sender, starting at 1. Used for logs and acknowledgements. |
| `payload` | object | Shape depends on `type`; validated below. |

Unknown fields inside the envelope or a payload are ignored so that optional
additions stay compatible. Unknown message **types** are not ignored.

## Messages

### `hello` — guest to host

Sent once when the guest agent starts, before any other message.

| Field | Required | Rules |
| --- | --- | --- |
| `image_version` | yes | Non-empty string, at most 256 characters. The exact built image identifier, not "latest". |
| `android_api_level` | yes | Integer from 1 to 1000. |
| `capabilities` | no | Array of at most 64 non-empty strings, each at most 64 characters. |

Capability names are informational in v1. The host must not assume a capability
works merely because it was advertised; `input` and `clipboard` still have to be
validated in their own milestones.

```json
{
  "protocol_version": 1,
  "type": "hello",
  "sequence": 1,
  "payload": {
    "image_version": "aosp_x86_64-15.0.0_r1",
    "android_api_level": 35,
    "capabilities": ["input", "health"]
  }
}
```

### `boot_state` — guest to host

| Field | Required | Rules |
| --- | --- | --- |
| `stage` | yes | `booting`, `ready`, `shutting_down` or `faulted`. |
| `detail` | no | String, at most 512 characters. Human-readable, no secrets. |

`ready` means the system UI and package manager are usable, not merely that the
kernel printed a line. `faulted` must be accompanied by a recovery path on the
host, not an infinite spinner.

### `health` — guest to host

| Field | Required | Rules |
| --- | --- | --- |
| `uptime_seconds` | yes | Non-negative integer. |
| `cpu_load_percent` | no | Finite number from 0 to 100. |
| `memory_available_bytes` | no | Non-negative integer. |

Absent fields mean "not measured", not zero. The host must display them as
unavailable rather than guessing.

### `ack` — guest to host

Acknowledges a host request or reports a rejected one. Version 1 defines no
host-to-guest request yet; `ack` exists now so the transport and codec are
bidirectional from the start and later additions do not change the framing.

| Field | Required | Rules |
| --- | --- | --- |
| `request_sequence` | yes | The `sequence` of the request being answered. |
| `ok` | yes | Boolean. |
| `error` | when `ok` is false | Non-empty string, at most 512 characters. |

An `error` on a successful acknowledgement produces a warning, because it
usually means the guest agent is confused.

## Sequencing and timeouts

- Each direction has its own `sequence` counter. The host does not reuse guest
  sequence values, and the guest does not reuse host values.
- v1 does not deduplicate retransmissions. The transport is a local virtual
  serial link; a dropped frame is treated as a protocol failure, not retried
  blindly.
- Initial host-side policy, to be tuned against real measurements in M1:
  - `hello` must arrive within 10 seconds of opening the port.
  - `boot_state: ready` must arrive within 120 seconds, or the instance is shown
    as **unverified/hung** with a recovery action.
  - `health` is expected roughly every 2 seconds but is optional.
- A partial frame that never completes is a timeout, not an excuse to buffer
  forever.

## Validation and error handling

The host codec (`veldroid_protocol`) validates every frame and reports structured
issues with stable codes:

| Code prefix | Meaning |
| --- | --- |
| `protocol.version` | Unsupported protocol version |
| `protocol.envelope.*` | Missing or mistyped envelope field, unknown type |
| `protocol.payload` | Payload is not a JSON object |
| `protocol.hello.*` | Invalid hello field |
| `protocol.boot_state.*` | Invalid boot stage or detail |
| `protocol.health.*` | Invalid health field |
| `protocol.ack.*` | Invalid acknowledgement |
| `protocol.frame.empty` | Zero-length frame |
| `protocol.frame.too_large` | Declared length above the cap |
| `protocol.frame.json` | Body is not valid JSON, or could not be decoded |

Recovery rules:

- **Malformed JSON** in a frame with a valid length: skip that frame, report it,
  and continue decoding the next frame. The length prefix still provides a
  trustworthy boundary.
- **Zero or oversized length**: the stream cannot be trusted, so the buffer is
  cleared. The connection should be re-established.
- **Semantically invalid message** (wrong version, unknown type, bad payload):
  report and drop it. Consumers never see invalid messages.

## Versioning

- `protocol_version` is a single integer for the whole channel.
- Adding an optional field to an existing payload is compatible and does not bump
  the version.
- Removing a field, changing its meaning, adding a required field, or adding a new
  `type` requires a version bump.
- A host and guest built from the same release ship the same protocol version. A
  mismatch is a hard failure with a clear message, never a partial session.

## Host-side usage

```cpp
#include "veldroid/protocol/control_channel.hpp"

protocol::BootStatus status;
status.stage = protocol::BootStage::Ready;

const auto envelope = protocol::make_message(
    protocol::MessageType::BootState, /*sequence=*/12,
    protocol::make_boot_state(status));

const auto frame = protocol::encode_frame(envelope);  // nullopt if invalid

protocol::FrameDecoder decoder;
decoder.append(bytes_from_guest);
veldroid::core::ValidationReport report;
for (const auto& message : decoder.drain(report)) {
    // message is structurally and semantically valid
}
```

`GuestChannel` in `protocol/guest_channel.hpp` is the integration point the
service should use instead of wiring the two pieces by hand:

```cpp
protocol::GuestChannel channel;
channel.open(now_ms);                 // clears any partial frame
channel.receive(bytes_from_guest, now_ms);
channel.tick(now_ms);

if (channel.session().terminal()) {
    const auto recovery =
        protocol::recovery_for(channel.session().snapshot());
}

// If the OS transport cannot be opened or read:
channel.fail_connection(now_ms, "named pipe open failed");
```

The channel applies decoded messages in arrival order and merges framing errors
into one report. A zero or oversized frame length clears the stream and moves the
session to `connection_failed`, because the frame boundary is no longer
trustworthy; malformed JSON and semantically invalid messages are skipped while
the next frame is still decoded.

## Host session state machine

`protocol/guest_session.hpp` turns validated messages into a boot state. It is
the thing the service and UI observe; they never reason about raw envelopes.

```
idle → awaiting_hello → booting → ready
                          │  └────→ shutting_down
                          ├──────→ faulted
                          └──────→ hung
idle or any non-terminal → connection_failed (transport error)
any non-idle → closed (host close)
```

| State | Entered when | Deadline |
| --- | --- | --- |
| `idle` | Before `open()`, or after `reset()`. | none |
| `awaiting_hello` | `open()`. Messages other than `hello` are ignored. | hello timeout |
| `booting` | Valid `hello`, or `boot_state:booting`. | ready timeout |
| `ready` | `boot_state:ready`. | none |
| `shutting_down` | `boot_state:shutting_down`. | shutdown timeout |
| `faulted` | `boot_state:faulted`, or an invalid message passed directly to `GuestSession` (the byte decoder normally drops invalid frames first). | none |
| `hung` | A deadline expired. | none |
| `connection_failed` | The byte transport could not be opened, or failed. | none |
| `closed` | Host called `close()`, or the process ended. | none |

Rules enforced by the class:

- `faulted`, `hung`, `connection_failed` and `closed` are terminal. Only `open()`
  recovers.
- `connection_failed` is distinct from `hung` and `faulted`: nothing was decoded
  from the guest, or the byte stream was lost. It is diagnosed from transport
  errors, not inferred from a quiet channel.
- A message before `hello` is ignored **without** consuming its sequence, so a
  late but valid handshake still succeeds.
- A message that arrives after a terminal state is ignored without re-validating
  it, so it cannot rewrite the terminal reason.
- Sequence numbers must strictly increase. Reused or older ones are ignored and
  warned about; they are not treated as a fault, because a duplicate is not
  proof of malice.
- Boot progress (`boot_state:booting` while already booting) never extends the
  boot deadline. Returning to booting from `ready` or `shutting_down` counts a
  reboot and starts a fresh ready deadline.
- `ready` during `shutting_down` is ignored with a warning; a shutdown must not be
  cancelled by a late status frame.
- The clock is injected by the caller. A backwards timestamp is a warning, not a
  crash, and never moves a deadline.
- Timeout defaults live in `GuestSessionPolicy` and are policy, not protocol.
  They must be confirmed by a measured boot in M1 before being presented as
  correct.

`hung` is deliberately distinct from `faulted`: a hang means the host stopped
hearing from the guest, while a fault is something the guest reported. The UI must
not collapse them into one message, because the recovery advice differs.

### Recovery advice

`recovery_for(snapshot)` returns a `GuestRecovery` with a stable `kind`, a short
`summary` and a `detail` that includes the recorded reason. It is advice only:
the session never stops, restarts or reconfigures anything.

| Terminal cause | Kind | Suggested action |
| --- | --- | --- |
| `connection_failed` | `reconnect` | Check that the emulator is running and the guest channel is configured, then reconnect. |
| `hung` before `hello` | `reconnect` | Reopen the channel; no handshake ever arrived. |
| `hung` during boot, or `faulted` | `restart` | Stop and start the instance; open diagnostics if it repeats. |
| `hung` during shutdown | `force_stop` | Force stop the instance. |
| `closed` | `none` | Nothing; the user or service closed it. |

The UI is not built yet, so these summaries are only exercised by tests. No
automated action is attached to them.

## Guest agent checklist

The agent is not written yet. It must:

- [ ] Open the virtio-serial port and send `hello` exactly once.
- [ ] Send `boot_state` transitions, including `faulted` with a reason.
- [ ] Emit `health` without blocking the UI thread.
- [ ] Validate incoming frames with the same limits before acting.
- [ ] Never execute a command, open a host path or read clipboard data based on a
      message in v1, because no such message exists.
- [ ] Log message type and sequence, never keystrokes or user content.
- [ ] Close cleanly on `shutting_down` rather than being killed.

## Non-goals in v1

- Input injection (protocol v2, M4).
- Clipboard and shared folders (M6, and only with explicit permission).
- File transfer, shell access, package installation.
- Remote access from another machine.

## Tests

`tests/test_control_channel.cpp` covers envelope round-trips, payload validation,
frame splitting/coalescing, oversize and zero-length frames, malformed JSON, and
the rule that invalid messages are never delivered to consumers.

`tests/test_guest_session.cpp` covers the state machine above with a fake clock:
handshake deadline, boot deadline, ready, reboot counting, shutdown timeout,
terminals, connection failure, recovery advice, duplicate/stale sequences,
invalid messages, reopen, and clock regressions.

`tests/test_guest_channel.cpp` covers the byte-stream binder: split and
coalesced frames, ordered delivery, malformed JSON followed by a valid frame,
semantically invalid frames that do not fault the session, zero/oversized frame
lengths that end the session as `connection_failed`, bytes before open or after a
terminal state, reconnect advice, and deadlines driven through `tick()`.
