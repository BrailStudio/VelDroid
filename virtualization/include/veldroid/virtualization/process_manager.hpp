#pragma once

#include "veldroid/core/file_lock.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace veldroid::virtualization {

struct QemuLaunchPlan;

/// One process launch, kept as an argv vector. Arguments are never joined into
/// a shell command; platform launchers quote the vector for the OS API.
struct ProcessSpec {
    std::vector<std::string> argv;
    std::filesystem::path working_directory;
    /// Hides the child console window on Windows. QEMU still creates its own
    /// display window; only the text console is suppressed. The child's stdout
    /// and stderr are not captured yet, so diagnostics come from the exit code
    /// and the guest control channel instead.
    bool hide_console = true;
};

struct ProcessExit {
    std::uint32_t code = 0;
    /// True when VelDroid requested termination rather than the process exiting
    /// on its own.
    bool forced = false;
};

/// A launched process. Implementations must not leave a live process tree
/// behind when the handle is destroyed; on Windows the job object does this.
class IProcess {
public:
    virtual ~IProcess() = default;

    [[nodiscard]] virtual std::uint64_t id() const = 0;

    /// Returns the exit status once, or nullopt while the process is running.
    /// A non-empty `error` means the wait itself failed.
    [[nodiscard]] virtual std::optional<ProcessExit> try_wait(std::string& error) = 0;

    /// Requests termination of the process and its children. Idempotent.
    [[nodiscard]] virtual bool terminate(std::string& error) = 0;
};

class IProcessLauncher {
public:
    virtual ~IProcessLauncher() = default;

    [[nodiscard]] virtual std::unique_ptr<IProcess> launch(const ProcessSpec& spec,
                                                           std::string& error) = 0;
};

/// Returns the Windows launcher with a kill-on-close job object on Windows. On
/// other platforms it returns a launcher that reports the operation as
/// unsupported; VelDroid is a Windows product.
[[nodiscard]] std::unique_ptr<IProcessLauncher> make_platform_process_launcher();

struct ProcessManagerPolicy {
    /// Time allowed for the guest to power off after the request is sent.
    std::int64_t graceful_shutdown_timeout_ms = 30'000;
    /// Time allowed for the process tree to disappear after forced termination.
    std::int64_t force_kill_timeout_ms = 5'000;
};

enum class ProcessState {
    Idle,
    Running,
    Stopping,
    Killing,
    Stopped,
    Failed,
};

/// Owns one VM process and its per-instance lock.
///
/// The manager never spawns a shell and never polls a wall clock on its own:
/// callers pass a monotonic millisecond value to `stop`, `force_stop` and
/// `poll`. This keeps shutdown timing testable and leaves the event loop in
/// control. Not thread-safe; poll from the owning service thread.
class ProcessManager {
public:
    /// Sends the guest power-off request. Returns false and fills `error` when
    /// the request could not be delivered; the process stays running.
    using PowerOffRequest = std::function<bool(std::string& error)>;

    explicit ProcessManager(std::unique_ptr<IProcessLauncher> launcher,
                            ProcessManagerPolicy policy = {});
    ~ProcessManager();

    ProcessManager(const ProcessManager&) = delete;
    ProcessManager& operator=(const ProcessManager&) = delete;
    ProcessManager(ProcessManager&&) = delete;
    ProcessManager& operator=(ProcessManager&&) = delete;

    /// Starts `spec` while holding `lock_path`. An existing owner of the lock
    /// makes this fail before anything is launched. `spec.argv[0]` is the
    /// executable and must not be empty.
    ///
    /// Invalid input or a busy instance lock leaves the state unchanged. A
    /// launch failure after the lock was acquired moves the state to `Failed`
    /// and releases the lock.
    [[nodiscard]] bool start(const ProcessSpec& spec,
                             std::filesystem::path lock_path,
                             std::string& error);

    /// Starts exactly the argv vector produced by `plan_launch`.
    [[nodiscard]] bool start(const QemuLaunchPlan& plan,
                             std::filesystem::path lock_path,
                             std::string& error);

    /// Starts the last spec again after the process reached `Stopped` or
    /// `Failed` and the instance lock is free.
    [[nodiscard]] bool restart(std::string& error);

    /// Requests graceful shutdown at `now_ms`. Without a power-off callback the
    /// process is terminated immediately. Returns false only when the request
    /// could not be delivered.
    [[nodiscard]] bool stop(std::int64_t now_ms, std::string& error);

    /// Terminates the process tree without a graceful request.
    [[nodiscard]] bool force_stop(std::int64_t now_ms, std::string& error);

    /// Checks the process, advances shutdown deadlines and captures the exit
    /// code. Safe to call in any state; does nothing when idle or terminal.
    void poll(std::int64_t now_ms);

    void set_power_off_request(PowerOffRequest request);

    [[nodiscard]] ProcessState state() const;
    [[nodiscard]] std::optional<ProcessExit> exit_status() const;
    /// Zero when no process handle is owned.
    [[nodiscard]] std::uint64_t process_id() const;
    [[nodiscard]] const std::string& last_error() const;
    /// Earliest shutdown deadline for the event loop, or nullopt.
    [[nodiscard]] std::optional<std::int64_t> next_deadline_ms() const;

private:
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool begin_force_stop(std::int64_t now_ms, std::string& error);
    void finish(ProcessExit exit);
    void fail(std::string message);

    std::unique_ptr<IProcessLauncher> launcher_;
    ProcessManagerPolicy policy_;
    PowerOffRequest power_off_;
    std::unique_ptr<IProcess> process_;
    std::unique_ptr<core::FileLock> lock_;
    ProcessSpec spec_;
    std::filesystem::path lock_path_;
    ProcessState state_ = ProcessState::Idle;
    std::optional<ProcessExit> exit_status_;
    std::string error_;
    std::int64_t stop_deadline_ms_ = 0;
    std::int64_t kill_deadline_ms_ = 0;
};

} // namespace veldroid::virtualization
