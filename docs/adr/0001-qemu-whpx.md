# ADR 0001 — QEMU with WHPX as the virtualization foundation

**Status:** Accepted · **Date:** 2026-12-03

## Context

VelDroid needs a virtual machine that can run an x86_64 Android guest on Windows
10/11 with hardware CPU acceleration, without writing a hypervisor.

## Decision

- Use QEMU as the virtual machine monitor.
- Prefer WHPX (Windows Hypervisor Platform) when `WHvGetCapability` reports a
  present hypervisor and QEMU was built with WHPX support.
- Fall back to TCG software emulation only as a clearly labelled compatibility
  path, never as a supported gaming configuration.
- Never modify Windows features or security settings to force WHPX to work.

The accelerator decision lives in `virtualization` and is returned as data
(`QemuLaunchPlan.accelerator`, `hardware_accelerated`, `warnings`) so the UI
cannot accidentally claim acceleration.

## Consequences

- QEMU's GPLv2 obligations apply to distribution; sources and build scripts must
  be published.
- WHPX availability depends on the host's hypervisor configuration; the product
  must explain this in plain language.
- TCG exists, so the app still starts on unsupported hosts, but it must say how
  slow it is.

## Alternatives considered

- Hyper-V API directly: more control, far more work, no proven graphics path.
- VirtualBox: no suitable Android graphics stack.
- Custom hypervisor: out of scope for a small team.
