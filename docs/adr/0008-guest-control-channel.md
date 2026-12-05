# ADR 0008 — Guest control channel and input transport

**Status:** Accepted for protocol version 1 · **Date:** 2026-12-03

## Context

There are two different channels in VelDroid and they must not be conflated:

1. **UI ↔ privileged host service.** The Qt application is unprivileged and talks
   to the service through local IPC (PRD §8.7). This is a Windows concern and is
   not specified here.
2. **Host service ↔ Android guest.** The service must learn whether Android is
   booting, ready or hung, and later must inject touch and key events for the
   keymapping engine.

Both are needed, but only the second one is a guest-visible protocol. Two
questions had to be answered before more code was written:

- What transport carries guest status and, eventually, injected input?
- Should input go through `adb`, which already exists and requires no guest
  agent?

`adb shell input` is tempting because it works on a stock image. It is also a
debug interface: it needs the adb daemon and key authorisation inside the guest,
it goes through a textual shell command per event, and it cannot express
multi-touch cleanly. Input latency is a headline requirement in the PRD, so this
decision cannot be deferred until the editor is built.

## Decision

### Transport

- Use a **virtio-serial port** for host↔guest control: QEMU exposes a chardev on
  the host, the guest sees a serial port, and the guest agent reads framed
  messages from it.
- The QEMU device arguments (chardev kind, pipe name, `virtserialport` name) are
  recorded with issue #10 when they are verified on real hardware. They are not
  asserted here from memory.
- The port is **not a network service**. It does not listen on TCP and cannot be
  reached by other machines or unprivileged local processes.

### Framing and schema

- Frames are a 4-byte **big-endian** length followed by UTF-8 JSON, capped at
  64 KiB per frame. Parsing lives in `veldroid_protocol`.
- Every envelope carries `protocol_version`, `type`, `sequence` and `payload`.
- Version 1 carries `hello`, `boot_state`, `health` and `ack`. See
  `docs/guest-protocol.md`.
- Unknown types, unknown versions, oversized frames and malformed payloads are
  rejected and logged. There is no silent downgrade and no "best effort" parse of
  an unknown message.

### Input

- Injected input will use the **same guest channel** in a later protocol version,
  after Milestone 1 proves the transport. It will not go through `adb`.
- `adb` remains the tool for APK installation and diagnostics. It is not a
  production input path and the UI must not depend on it being available.

### Security rules

- The channel has **no command execution, no shell, no file paths and no
  clipboard payloads** in version 1. A message type is a fixed, allowlisted
  schema, not an RPC method name.
- The guest agent validates the envelope and payload again; the host does not
  assume the guest is trustworthy and the guest does not assume the host is.
- Logs record message type, sequence and validation errors, never key events or
  payload contents that could be user data.

## Why not adb

- It adds a daemon and an authorisation key exchange to every instance.
- Each injected event becomes a process or shell round-trip, which is the wrong
  latency profile for a 60–120 Hz input path.
- Output is text intended for humans; parsing it is brittle and localized.
- It is a large debug surface to leave enabled in a shipping product.

## Why not the alternatives

| Option | Why it was rejected |
| --- | --- |
| TCP on localhost | Any local process can connect; firewall prompts; port collisions; no per-user boundary |
| Named pipe directly into the guest | The guest is a VM, not a Windows process; there is no shared kernel object |
| vhost-vsock | A Linux-host feature; Windows host support is not something this project can rely on |
| Shared memory | Needs its own synchronisation and framing, and has no natural per-message validation |
| QEMU QMP `input-send-event` | No guest agent needed for keys and pointer, but it cannot inject arbitrary touch or multi-touch events, which is what keymapping mostly produces. Using it would split input across two mechanisms. |
| `adb` only | Debug tool, textual, high latency, poor multi-touch, extra daemon |

## Consequences

- The guest image must include the virtio-serial driver and a small agent. If the
  driver is missing, boot detection falls back to process and port heuristics and
  must label the state **unverified**, never "ready".
- Host and guest protocol versions ship together. A mismatch is a hard error with
  a recovery action, not a partially working session.
- The guest agent is a new attack surface. It gets its own threat review before
  shared folders or clipboard are added.
- Protocol version 2 adds input batches. Because v1 rejects unknown types, an old
  host cannot half-apply input from a newer guest.
- A hung guest can leave a frame half-written. The host applies a read timeout and
  reports "guest unresponsive" rather than waiting forever.
- A failure to open or read the byte transport is tracked as `connection_failed`,
  distinct from `hung`; it carries reconnect advice and never pretends a guest
  message was received.

## Open items

- Exact QEMU chardev arguments and pipe naming per instance (issue #10).
- Whether the guest agent is a native service or a small Java process; this
  depends on the image build in issue #3.
- Input batch schema and multi-touch semantics (M4, issue #16). Deliberately not
  frozen before the transport is proven.

## References

- PRD §8.6 (input architecture), §8.7 (IPC and service boundaries), §11.3.
- `protocol/include/veldroid/protocol/control_channel.hpp`
- `docs/guest-protocol.md`
