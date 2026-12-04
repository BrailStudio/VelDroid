# ADR 0011 — QEMU process containment

- Status: Accepted
- Date: 2026-12-04
- Supersedes: none
- Related: ADR 0001 (QEMU with WHPX)

## Context

VelDroid starts QEMU as a child process. If the service crashes, is killed by
the user or fails to shut down cleanly, QEMU and its worker threads must not
survive. A surviving VM keeps RAM and CPU reserved, holds the disk image and can
confuse the next launch. Command strings must also never be assembled from user
input, because instance names, image paths and extra arguments would otherwise
become a shell-injection surface.

Graceful shutdown needs a different path from forced shutdown: Android should be
asked to power off and given time, but a guest that ignores the request must not
block the host forever. Shutdown timing must be testable without sleeping in unit
tests.

## Decision

1. Launch is always an argv vector. `CreateProcessW` is given a quoted command
   line built from that vector; no shell, `cmd.exe` or `ShellExecute` is used.
2. On Windows, the child is created suspended, assigned to a job object with
   `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, and only then resumed. Destroying the
   job handle kills the whole tree, including if VelDroid dies without running
   any cleanup code.
3. A failed job-object setup aborts the launch. VelDroid does not silently run
   QEMU outside containment.
4. A per-instance OS file lock is acquired before launch and held for the
   process lifetime. It is released only after the process handle is destroyed,
   so a second instance cannot claim the lock while QEMU is still alive. The OS
   releases the lock if the process dies, so no stale PID file is needed.
5. The manager exposes Running, Stopping, Killing, Stopped and Failed states.
   Graceful shutdown waits for a caller-supplied power-off request with a
   deadline, then escalates to a forced kill. All deadlines are driven by an
   injected monotonic millisecond value; the manager never sleeps or reads a
   clock itself.

## Consequences

- VelDroid is Windows-first: the platform launcher reports "not implemented" on
  other operating systems. The state machine remains testable with fakes.
- Assigning a process that is already in another job relies on nested jobs,
  which Windows 8 and later support. If the environment forbids it, the launch
  fails loudly instead of weakening containment.
- QEMU stdout/stderr are not captured by this layer. Diagnosing a failed launch
  relies on the exit code and, later, the guest control channel.
- The default 30 s graceful and 5 s forced timeouts are policy, not measured
  values, until a real Android boot and shutdown are observed.
- `ProcessExit::forced` distinguishes a requested termination from a guest
  crash; it does not claim that the guest shut down cleanly.

## Alternatives considered

- **`taskkill /T /F`**: spawns a shell, depends on locale and tool availability,
  and races with process-ID reuse.
- **QEMU QMP `quit`**: requires a live guest and a working QMP channel, and does
  nothing if the host process has already crashed.
- **Plain child process with no job**: leaves QEMU alive when VelDroid exits
  abnormally, which is the exact failure this ADR exists to prevent.
- **Kill by PID on a timer**: cannot prove tree containment and can target a
  recycled PID.
