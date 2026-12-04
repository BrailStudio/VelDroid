#include "veldroid/virtualization/process_manager.hpp"

#include "veldroid/core/file_lock.hpp"
#include "veldroid/virtualization/qemu_command_builder.hpp"

#include <limits>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace veldroid::virtualization {
namespace {

#ifdef _WIN32

std::string os_error(const char* action) {
    const DWORD code = ::GetLastError();
    return std::string(action) + " failed (Win32 error " + std::to_string(code) + "): " +
           std::system_category().message(static_cast<int>(code));
}

/// Owns a Win32 handle. Constructed empty or with an open handle; a failed
/// creation is kept as "empty" so ordinary scope exit is enough on all paths.
class WinHandle {
public:
    WinHandle() = default;
    explicit WinHandle(HANDLE handle) : handle_(handle) {}
    ~WinHandle() { reset(); }

    WinHandle(const WinHandle&) = delete;
    WinHandle& operator=(const WinHandle&) = delete;

    [[nodiscard]] HANDLE get() const { return handle_; }
    [[nodiscard]] explicit operator bool() const {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }

    HANDLE release() {
        HANDLE released = handle_;
        handle_ = nullptr;
        return released;
    }

    void reset(HANDLE handle = nullptr) {
        if (handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE) {
            ::CloseHandle(handle_);
        }
        handle_ = handle;
    }

private:
    HANDLE handle_ = nullptr;
};

bool widen_utf8(std::string_view text, std::wstring& result) {
    result.clear();
    if (text.empty()) {
        return true;
    }
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return false;
    }
    const int length = static_cast<int>(text.size());
    const int required = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                               length, nullptr, 0);
    if (required <= 0) {
        return false;
    }
    result.resize(static_cast<std::size_t>(required));
    return ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length,
                                 result.data(), required) == required;
}

/// Quotes one argument using the rules that CommandLineToArgvW and the MSVC
/// runtime use, so a path with spaces, quotes or trailing backslashes survives
/// without ever passing through a shell.
std::wstring quote_argument(std::wstring_view argument) {
    if (argument.empty()) {
        return L"\"\"";
    }
    if (argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        return std::wstring(argument);
    }

    std::wstring quoted;
    quoted.push_back(L'"');
    std::size_t index = 0;
    while (true) {
        std::size_t backslashes = 0;
        while (index < argument.size() && argument[index] == L'\\') {
            ++backslashes;
            ++index;
        }
        if (index == argument.size()) {
            quoted.append(backslashes * 2, L'\\');
            break;
        }
        if (argument[index] == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
        } else {
            quoted.append(backslashes, L'\\');
            quoted.push_back(argument[index]);
        }
        ++index;
    }
    quoted.push_back(L'"');
    return quoted;
}

class Win32Process final : public IProcess {
public:
    Win32Process(HANDLE process, HANDLE job, std::uint64_t id)
        : process_(process), job_(job), id_(id) {}

    ~Win32Process() override {
        // Closing the job is what guarantees the tree dies with VelDroid.
        // Terminate explicitly so the contract does not depend on flag timing.
        if (job_ != nullptr) {
            ::TerminateJobObject(job_, 1);
            ::CloseHandle(job_);
            job_ = nullptr;
        }
        if (process_ != nullptr) {
            ::CloseHandle(process_);
            process_ = nullptr;
        }
    }

    Win32Process(const Win32Process&) = delete;
    Win32Process& operator=(const Win32Process&) = delete;

    [[nodiscard]] std::uint64_t id() const override { return id_; }

    [[nodiscard]] std::optional<ProcessExit> try_wait(std::string& error) override {
        error.clear();
        if (exit_) {
            return exit_;
        }

        const DWORD wait = ::WaitForSingleObject(process_, 0);
        if (wait == WAIT_TIMEOUT) {
            return std::nullopt;
        }
        if (wait != WAIT_OBJECT_0) {
            error = wait == WAIT_FAILED ? os_error("WaitForSingleObject")
                                        : "WaitForSingleObject returned an unexpected result";
            return std::nullopt;
        }

        DWORD code = 0;
        if (::GetExitCodeProcess(process_, &code) == FALSE) {
            error = os_error("GetExitCodeProcess");
            return std::nullopt;
        }
        exit_ = ProcessExit{static_cast<std::uint32_t>(code), termination_requested_};
        return exit_;
    }

    [[nodiscard]] bool terminate(std::string& error) override {
        error.clear();
        termination_requested_ = true;
        if (exit_) {
            return true;
        }
        if (job_ == nullptr) {
            error = "the process has no job object to terminate";
            return false;
        }
        if (::TerminateJobObject(job_, 1) == FALSE) {
            error = os_error("TerminateJobObject");
            return false;
        }
        return true;
    }

private:
    HANDLE process_ = nullptr;
    HANDLE job_ = nullptr;
    std::uint64_t id_ = 0;
    std::optional<ProcessExit> exit_;
    bool termination_requested_ = false;
};

class Win32ProcessLauncher final : public IProcessLauncher {
public:
    [[nodiscard]] std::unique_ptr<IProcess> launch(const ProcessSpec& spec,
                                                   std::string& error) override {
        error.clear();
        if (spec.argv.empty()) {
            error = "process argv is empty";
            return nullptr;
        }
        if (spec.argv[0].empty()) {
            error = "process executable is empty";
            return nullptr;
        }

        std::wstring command_line;
        for (std::size_t index = 0; index < spec.argv.size(); ++index) {
            std::wstring wide;
            if (!widen_utf8(spec.argv[index], wide)) {
                error = "argument " + std::to_string(index) + " is not valid UTF-8";
                return nullptr;
            }
            if (index != 0) {
                command_line.push_back(L' ');
            }
            command_line.append(quote_argument(wide));
        }

        std::wstring working_directory;
        if (!spec.working_directory.empty()) {
            std::error_code ec;
            if (!std::filesystem::is_directory(spec.working_directory, ec) || ec) {
                error = "working directory does not exist: " +
                        spec.working_directory.string();
                return nullptr;
            }
            working_directory = spec.working_directory.wstring();
        }

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        DWORD flags = CREATE_SUSPENDED;
        if (spec.hide_console) {
            startup.dwFlags = STARTF_USESHOWWINDOW;
            startup.wShowWindow = SW_HIDE;
            flags |= CREATE_NO_WINDOW;
        }

        PROCESS_INFORMATION info{};
        if (::CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, FALSE, flags,
                             nullptr,
                             working_directory.empty() ? nullptr : working_directory.c_str(),
                             &startup, &info) == FALSE) {
            error = os_error("CreateProcess");
            return nullptr;
        }

        WinHandle process(info.hProcess);
        WinHandle thread(info.hThread);
        WinHandle job(::CreateJobObjectW(nullptr, nullptr));
        if (!job) {
            error = os_error("CreateJobObject");
            ::TerminateProcess(process.get(), 1);
            return nullptr;
        }

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (::SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits,
                                      sizeof(limits)) == FALSE) {
            error = os_error("SetInformationJobObject");
            ::TerminateProcess(process.get(), 1);
            return nullptr;
        }
        if (::AssignProcessToJobObject(job.get(), process.get()) == FALSE) {
            error = os_error("AssignProcessToJobObject");
            ::TerminateProcess(process.get(), 1);
            return nullptr;
        }
        if (::ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
            error = os_error("ResumeThread");
            ::TerminateJobObject(job.get(), 1);
            return nullptr;
        }

        const DWORD process_id = ::GetProcessId(process.get());
        if (process_id == 0) {
            error = os_error("GetProcessId");
            ::TerminateJobObject(job.get(), 1);
            return nullptr;
        }

        return std::make_unique<Win32Process>(process.release(), job.release(),
                                              static_cast<std::uint64_t>(process_id));
    }
};

#else

class UnsupportedProcessLauncher final : public IProcessLauncher {
public:
    [[nodiscard]] std::unique_ptr<IProcess> launch(const ProcessSpec& spec,
                                                   std::string& error) override {
        (void)spec;
        error = "process launching is only implemented on Windows";
        return nullptr;
    }
};

#endif

} // namespace

std::unique_ptr<IProcessLauncher> make_platform_process_launcher() {
#ifdef _WIN32
    return std::make_unique<Win32ProcessLauncher>();
#else
    return std::make_unique<UnsupportedProcessLauncher>();
#endif
}

ProcessManager::ProcessManager(std::unique_ptr<IProcessLauncher> launcher,
                               ProcessManagerPolicy policy)
    : launcher_(std::move(launcher)), policy_(policy) {}

ProcessManager::~ProcessManager() {
    // The process handle must go first: destroying it kills the tree, and only
    // then may another VelDroid process claim the instance lock.
    process_.reset();
    lock_.reset();
}

bool ProcessManager::start(const ProcessSpec& spec, std::filesystem::path lock_path,
                           std::string& error) {
    error.clear();
    if (active()) {
        error = "a process is already running for this instance";
        return false;
    }
    if (spec.argv.empty()) {
        error = "process argv is empty";
        return false;
    }
    if (spec.argv[0].empty()) {
        error = "process executable is empty";
        return false;
    }
    if (lock_path.empty()) {
        error = "instance lock path is empty";
        return false;
    }
    if (!launcher_) {
        error = "no process launcher is configured";
        return false;
    }

    auto instance_lock = core::FileLock::try_acquire(lock_path, error);
    if (!instance_lock) {
        return false;
    }

    std::string launch_error;
    auto process = launcher_->launch(spec, launch_error);
    if (!process) {
        error = launch_error.empty() ? "the process could not be launched" : launch_error;
        state_ = ProcessState::Failed;
        exit_status_.reset();
        error_ = error;
        return false;
    }

    process_ = std::move(process);
    lock_ = std::move(instance_lock);
    lock_path_ = std::move(lock_path);
    spec_ = spec;
    state_ = ProcessState::Running;
    exit_status_.reset();
    stop_deadline_ms_ = 0;
    kill_deadline_ms_ = 0;
    error_.clear();
    return true;
}

bool ProcessManager::start(const QemuLaunchPlan& plan, std::filesystem::path lock_path,
                           std::string& error) {
    error.clear();
    if (plan.argv.empty()) {
        error = "launch plan has no arguments";
        return false;
    }
    ProcessSpec spec;
    spec.argv = plan.argv;
    return start(spec, std::move(lock_path), error);
}

bool ProcessManager::restart(std::string& error) {
    error.clear();
    if (spec_.argv.empty()) {
        error = "there is no previous launch to restart";
        return false;
    }
    if (state_ != ProcessState::Stopped && state_ != ProcessState::Failed) {
        error = "restart is only possible after the process stopped or failed";
        return false;
    }
    return start(spec_, lock_path_, error);
}

bool ProcessManager::stop(std::int64_t now_ms, std::string& error) {
    error.clear();
    if (!active()) {
        error = "no running process";
        return false;
    }
    if (state_ != ProcessState::Running) {
        // A stop or kill is already in progress.
        return true;
    }

    if (!power_off_) {
        return begin_force_stop(now_ms, error);
    }
    if (!power_off_(error)) {
        if (error.empty()) {
            error = "the guest power-off request was not delivered";
        }
        error_ = error;
        return false;
    }

    state_ = ProcessState::Stopping;
    stop_deadline_ms_ = now_ms + policy_.graceful_shutdown_timeout_ms;
    error_.clear();
    return true;
}

bool ProcessManager::force_stop(std::int64_t now_ms, std::string& error) {
    error.clear();
    if (!active()) {
        error = "no running process";
        return false;
    }
    if (state_ == ProcessState::Killing) {
        return true;
    }
    return begin_force_stop(now_ms, error);
}

void ProcessManager::poll(std::int64_t now_ms) {
    if (!active() || !process_) {
        return;
    }

    std::string wait_error;
    const auto exit = process_->try_wait(wait_error);
    if (!wait_error.empty()) {
        fail(std::move(wait_error));
        return;
    }
    if (exit) {
        finish(*exit);
        return;
    }

    if (state_ == ProcessState::Stopping && now_ms >= stop_deadline_ms_) {
        std::string stop_error;
        if (!begin_force_stop(now_ms, stop_error)) {
            error_ = stop_error;
        }
        return;
    }
    if (state_ == ProcessState::Killing && now_ms >= kill_deadline_ms_) {
        fail("the process did not exit after forced termination");
    }
}

void ProcessManager::set_power_off_request(PowerOffRequest request) {
    power_off_ = std::move(request);
}

ProcessState ProcessManager::state() const { return state_; }

std::optional<ProcessExit> ProcessManager::exit_status() const { return exit_status_; }

std::uint64_t ProcessManager::process_id() const {
    return process_ ? process_->id() : 0;
}

const std::string& ProcessManager::last_error() const { return error_; }

std::optional<std::int64_t> ProcessManager::next_deadline_ms() const {
    if (state_ == ProcessState::Stopping) {
        return stop_deadline_ms_;
    }
    if (state_ == ProcessState::Killing) {
        return kill_deadline_ms_;
    }
    return std::nullopt;
}

bool ProcessManager::active() const {
    return state_ == ProcessState::Running || state_ == ProcessState::Stopping ||
           state_ == ProcessState::Killing;
}

bool ProcessManager::begin_force_stop(std::int64_t now_ms, std::string& error) {
    if (!process_) {
        fail("the process handle is missing");
        error = error_;
        return false;
    }
    if (!process_->terminate(error)) {
        if (error.empty()) {
            error = "the process could not be terminated";
        }
        const std::string message = error;
        fail(message);
        error = message;
        return false;
    }
    state_ = ProcessState::Killing;
    kill_deadline_ms_ = now_ms + policy_.force_kill_timeout_ms;
    error_.clear();
    return true;
}

void ProcessManager::finish(ProcessExit exit) {
    process_.reset();
    lock_.reset();
    state_ = ProcessState::Stopped;
    exit_status_ = exit;
    stop_deadline_ms_ = 0;
    kill_deadline_ms_ = 0;
    error_.clear();
}

void ProcessManager::fail(std::string message) {
    if (message.empty()) {
        message = "the process manager failed";
    }
    error_ = std::move(message);
    state_ = ProcessState::Failed;
    exit_status_.reset();
    process_.reset();
    lock_.reset();
    stop_deadline_ms_ = 0;
    kill_deadline_ms_ = 0;
}

} // namespace veldroid::virtualization
