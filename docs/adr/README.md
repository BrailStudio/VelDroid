# Architecture decision records

| ADR | Decision | Status |
| --- | --- | --- |
| [0001](0001-qemu-whpx.md) | QEMU with WHPX, TCG only as a labelled fallback | Accepted |
| [0002](0002-qt-quick-ui.md) | Qt 6 Quick desktop shell, optional build | Accepted |
| [0003](0003-versioned-json-config.md) | Versioned JSON configuration with validation | Accepted |
| [0004](0004-renderer-honesty.md) | Renderer capability reported, never assumed | Accepted |
| [0005](0005-keymaps-outside-guest.md) | Keymaps on host, normalized coordinates | Accepted |
| [0006](0006-guest-api-level.md) | Guest is Android 15 / API 35, x86_64, no GMS | Accepted, provisional |
| [0007](0007-benchmark-methodology.md) | Benchmark records are validated, context-comparable JSON | Accepted |
| [0008](0008-guest-control-channel.md) | Guest control over virtio-serial; input not over adb | Accepted |
| [0009](0009-instance-config-persistence.md) | Atomic config writes, OS writer lock, explicit newer-schema state | Accepted |
| [0010](0010-structured-logging-and-diagnostics.md) | JSON log records, field redaction, rotation, consent-gated support bundles | Accepted |
| [0011](0011-process-containment.md) | argv-only launch, kill-on-close job object, injected shutdown deadlines | Accepted |

New decisions get a numbered file. Superseded ADRs stay in place with a status
change; they are never deleted.
