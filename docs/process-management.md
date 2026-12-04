# Process management

`veldroid_virtualization` owns the QEMU process. The implementation is in
`virtualization/src/process_manager.cpp`; the public contract is
`virtualization/include/veldroid/virtualization/process_manager.hpp`.

This layer is tested with fake processes on every platform and with real child
processes on Windows. It has **not** been exercised against a real QEMU binary
yet, because no QEMU build is committed and no guest image boots.

## Launching

A launch is an argv vector (`ProcessSpec::argv`). Arguments are never joined
into a shell string and no shell is spawned.

On Windows the launcher:

1. Rejects an empty vector or an empty executable.
2. Converts each argument from UTF-8 and quotes it with the
   `CommandLineToArgvW` / MSVC runtime rules, so spaces, quotes and trailing
   backslashes survive.
3. Calls `CreateProcessW` with `CREATE_SUSPENDED`, optionally with
   `CREATE_NO_WINDOW` when `hide_console` is set.
4. Creates a job object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, enables
   `LockFileEx`-style containment through `AssignProcessToJobObject`, and only
   then resumes the child.

Assigning the job before the first instruction runs means QEMU cannot spawn a
worker that escapes containment. If any job-object step fails, the launch is
refused and the half-started process is terminated; the manager never falls
back to an uncontained process.

`QemuLaunchPlan::argv` from `plan_launch` can be passed directly to
`ProcessManager::start`, so the planner and the launcher cannot disagree about
the command line.

## Containment

The job handle is owned by the process handle. Destroying the process handle:

1. Calls `TerminateJobObject`.
2. Closes the job, which also kills the tree if termination was incomplete.
3. Closes the process handle.

This is what protects VelDroid if the service exits, crashes or is killed: the
kernel closes its handles and the job object kills QEMU and its children. The
per-instance file lock is released by the same handle lifetime, but the
`ProcessManager` destroys the process before releasing the lock so another
instance cannot claim the lock while QEMU is still alive.

On non-Windows platforms the platform launcher reports
"process launching is only implemented on Windows". VelDroid is a Windows
product; the Linux CI job only exercises the platform-independent state machine
with fakes.

## State machine

```
Idle ──start──▶ Running ──stop (power-off delivered)──▶ Stopping
                   │                                       │
                   │ stop (no callback)                    │ deadline
                   └──────────────▶ Killing ◀──────────────┘
                                      │
                          exit ───────┴── deadline ──▶ Failed
                            │
                            ▼
                         Stopped
```

- `start` fails without changing state for invalid input or a busy instance
  lock. A launch failure after the lock is acquired moves to `Failed` and
  releases the lock.
- `stop(now_ms)` prefers the guest power-off callback. Without a callback, or
  when the callback is not installed, it terminates immediately. If the
  callback returns false the process stays `Running` and the error is returned.
- `poll(now_ms)` checks the process first, captures the exit code, then applies
  shutdown deadlines. A graceful timeout escalates to a forced kill; a kill
  timeout marks the manager `Failed`.
- `restart` is only allowed from `Stopped` or `Failed` and reuses the last
  successfully launched spec.
- Time is injected. The manager never calls a clock, sleeps or polls on its own;
  the service event loop supplies a monotonic millisecond value. Defaults are
  30 s for a graceful guest power-off and 5 s for the process tree to disappear.
  Those numbers are policy, not measurements.

`ProcessExit::forced` is true when VelDroid requested termination. A non-zero
exit code from a forced stop is normal.

## Instance lock

`start` acquires an exclusive, non-blocking `FileLock` on the supplied path
before launching anything. A second manager that points at the same path fails
with "another VelDroid process already owns this lock" and does not call the
launcher. The lock belongs to the OS handle, so a crashed process releases it
automatically; there is no stale PID file to clean up.

## Tests

Unit tests cover the state transitions with a fake launcher and fake process:
exit-code capture, graceful/timeout/forced shutdown, power-off failure, launch
failure recovery, lock contention, restart, wait failure and deadline exposure.

Windows-only integration tests build `veldroid_test_child`, which writes its own
PID and then sleeps. The tests prove that:

- `force_stop` kills the real child, and
- destroying the process handle alone kills the child through the job object.

These tests skip if the fixture executable cannot be found. They run in the
Windows CI job.

## Known limits

- stdout/stderr from QEMU are not captured. A failing launch is diagnosed from
  the exit code and, later, the guest control channel. Log capture is separate
  work.
- The launcher has no POSIX implementation.
- The job-object path assumes nested jobs are permitted. The launcher fails
  loudly rather than silently weakening containment.
- No disk-image validation, QEMU version check or guest power-off transport is
  wired here yet; those belong to the service and the control channel.
- The 30 s / 5 s defaults have not been validated against a real Android boot
  or shutdown.
