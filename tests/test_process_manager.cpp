#include "veldroid/core/file_lock.hpp"
#include "veldroid/virtualization/process_manager.hpp"
#include "veldroid/virtualization/qemu_command_builder.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

namespace fs = std::filesystem;

using veldroid::core::FileLock;
using veldroid::virtualization::IProcess;
using veldroid::virtualization::IProcessLauncher;
using veldroid::virtualization::ProcessExit;
using veldroid::virtualization::ProcessManager;
using veldroid::virtualization::ProcessSpec;
using veldroid::virtualization::ProcessState;
using veldroid::virtualization::QemuLaunchPlan;
using veldroid::virtualization::make_platform_process_launcher;

std::string unique_name(std::string_view prefix) {
    static std::atomic<std::uint64_t> counter{0};
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string(prefix) + "-" + std::to_string(ticks) + "-" +
           std::to_string(counter.fetch_add(1));
}

class TempDirectory {
public:
    TempDirectory() : path_(fs::temp_directory_path() / unique_name("veldroid-process-test")) {
        std::error_code ignored;
        fs::create_directories(path_, ignored);
    }
    ~TempDirectory() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class FakeProcess final : public IProcess {
public:
    explicit FakeProcess(std::uint64_t process_id) : id_(process_id) {}

    [[nodiscard]] std::uint64_t id() const override { return id_; }

    [[nodiscard]] std::optional<ProcessExit> try_wait(std::string& error) override {
        error.clear();
        if (wait_fails) {
            error = wait_error;
            return std::nullopt;
        }
        if (running) {
            return std::nullopt;
        }
        return ProcessExit{exit_code, forced};
    }

    [[nodiscard]] bool terminate(std::string& error) override {
        error.clear();
        ++terminate_calls;
        if (!terminate_succeeds) {
            error = "terminate refused";
            return false;
        }
        forced = true;
        if (exit_on_terminate) {
            running = false;
        }
        return true;
    }

    bool running = true;
    bool forced = false;
    bool terminate_succeeds = true;
    bool exit_on_terminate = true;
    bool wait_fails = false;
    int terminate_calls = 0;
    std::uint32_t exit_code = 0;
    std::string wait_error = "wait failed";

private:
    std::uint64_t id_ = 0;
};

class FakeLauncher final : public IProcessLauncher {
public:
    [[nodiscard]] std::unique_ptr<IProcess> launch(const ProcessSpec& spec,
                                                   std::string& error) override {
        error.clear();
        specs.push_back(spec);
        if (fail_next) {
            fail_next = false;
            error = "launch refused";
            return nullptr;
        }
        auto process = std::make_unique<FakeProcess>(next_id++);
        last = process.get();
        return process;
    }

    std::vector<ProcessSpec> specs;
    FakeProcess* last = nullptr;
    bool fail_next = false;
    std::uint64_t next_id = 100;
};

class Harness {
public:
    Harness()
        : launcher_(std::make_unique<FakeLauncher>()),
          view_(launcher_.get()),
          manager_(std::move(launcher_)) {}

    [[nodiscard]] FakeLauncher* view() const { return view_; }
    [[nodiscard]] ProcessManager& manager() { return manager_; }

private:
    std::unique_ptr<FakeLauncher> launcher_;
    FakeLauncher* view_;
    ProcessManager manager_;
};

ProcessSpec qemu_spec() {
    ProcessSpec spec;
    spec.argv = {"qemu-system-x86_64.exe", "-accel", "whpx", "-m", "4096"};
    return spec;
}

} // namespace

TEST(ProcessManager, RejectsEmptyArgumentsAndMissingLockPath) {
    Harness harness;
    auto& manager = harness.manager();
    std::string error;

    ProcessSpec empty;
    EXPECT_FALSE(manager.start(empty, fs::path("instance.lock"), error));
    EXPECT_NE(error.find("argv is empty"), std::string::npos);
    EXPECT_EQ(manager.state(), ProcessState::Idle);

    ProcessSpec no_executable;
    no_executable.argv = {""};
    EXPECT_FALSE(manager.start(no_executable, fs::path("instance.lock"), error));
    EXPECT_NE(error.find("executable is empty"), std::string::npos);
    EXPECT_EQ(manager.state(), ProcessState::Idle);

    EXPECT_FALSE(manager.start(qemu_spec(), {}, error));
    EXPECT_NE(error.find("lock path is empty"), std::string::npos);
    EXPECT_EQ(manager.state(), ProcessState::Idle);

    EXPECT_TRUE(harness.view()->specs.empty());
}

TEST(ProcessManager, StartRunsTheArgvAndCapturesTheExitCode) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    const auto spec = qemu_spec();
    std::string error;

    ASSERT_TRUE(manager.start(spec, lock_path, error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Running);
    EXPECT_EQ(manager.process_id(), 100U);
    EXPECT_FALSE(manager.exit_status().has_value());
    EXPECT_EQ(manager.next_deadline_ms(), std::nullopt);
    ASSERT_EQ(view->specs.size(), 1U);
    EXPECT_EQ(view->specs[0].argv, spec.argv);
    EXPECT_TRUE(view->specs[0].hide_console);
    ASSERT_NE(view->last, nullptr);

    view->last->running = false;
    view->last->exit_code = 7;
    manager.poll(0);

    EXPECT_EQ(manager.state(), ProcessState::Stopped);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_EQ(manager.exit_status()->code, 7U);
    EXPECT_FALSE(manager.exit_status()->forced);
    EXPECT_EQ(manager.process_id(), 0U);

    // The instance lock is released once the process is gone.
    std::string lock_error;
    const auto lock = FileLock::try_acquire(lock_path, lock_error);
    EXPECT_TRUE(lock != nullptr) << lock_error;

    // Later polls keep the captured result.
    manager.poll(1000);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_EQ(manager.exit_status()->code, 7U);
}

TEST(ProcessManager, SecondManagerCannotStartWhileTheLockIsHeld) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";

    Harness first;
    std::string error;
    ASSERT_TRUE(first.manager().start(qemu_spec(), lock_path, error)) << error;
    ASSERT_EQ(first.manager().state(), ProcessState::Running);

    Harness second;
    EXPECT_FALSE(second.manager().start(qemu_spec(), lock_path, error));
    EXPECT_NE(error.find("already owns"), std::string::npos);
    EXPECT_EQ(second.manager().state(), ProcessState::Idle);
    EXPECT_TRUE(second.view()->specs.empty());
}

TEST(ProcessManager, LaunchFailureMarksFailedAndReleasesTheLock) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    view->fail_next = true;
    EXPECT_FALSE(manager.start(qemu_spec(), lock_path, error));
    EXPECT_NE(error.find("launch refused"), std::string::npos);
    EXPECT_EQ(manager.state(), ProcessState::Failed);
    EXPECT_NE(manager.last_error().find("launch refused"), std::string::npos);
    EXPECT_EQ(view->specs.size(), 1U);

    std::string lock_error;
    EXPECT_TRUE(FileLock::try_acquire(lock_path, lock_error) != nullptr) << lock_error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Running);
}

TEST(ProcessManager, StopWithoutPowerOffTerminatesImmediately) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    ASSERT_NE(view->last, nullptr);

    ASSERT_TRUE(manager.stop(1000, error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Killing);
    EXPECT_EQ(view->last->terminate_calls, 1);
    EXPECT_EQ(manager.next_deadline_ms(), std::optional<std::int64_t>(6000));

    manager.poll(1000);
    EXPECT_EQ(manager.state(), ProcessState::Stopped);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_TRUE(manager.exit_status()->forced);
    EXPECT_EQ(manager.next_deadline_ms(), std::nullopt);

    // Stopping an already stopped process is refused rather than a silent no-op.
    EXPECT_FALSE(manager.stop(2000, error));
    EXPECT_NE(error.find("no running process"), std::string::npos);
}

TEST(ProcessManager, GracefulStopWaitsForTheGuestToExit) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    int requests = 0;
    manager.set_power_off_request([&requests](std::string& request_error) {
        ++requests;
        request_error.clear();
        return true;
    });

    ASSERT_TRUE(manager.stop(0, error)) << error;
    EXPECT_EQ(requests, 1);
    EXPECT_EQ(manager.state(), ProcessState::Stopping);
    EXPECT_EQ(manager.next_deadline_ms(), std::optional<std::int64_t>(30000));
    EXPECT_EQ(view->last->terminate_calls, 0);

    manager.poll(29999);
    EXPECT_EQ(manager.state(), ProcessState::Stopping);
    EXPECT_EQ(view->last->terminate_calls, 0);

    view->last->running = false;
    view->last->exit_code = 0;
    manager.poll(30000);
    EXPECT_EQ(manager.state(), ProcessState::Stopped);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_FALSE(manager.exit_status()->forced);
}

TEST(ProcessManager, GracefulTimeoutEscalatesToAForcedKill) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    manager.set_power_off_request([](std::string& request_error) {
        request_error.clear();
        return true;
    });
    ASSERT_TRUE(manager.stop(0, error)) << error;
    ASSERT_EQ(manager.state(), ProcessState::Stopping);

    manager.poll(30000);
    EXPECT_EQ(manager.state(), ProcessState::Killing);
    EXPECT_EQ(view->last->terminate_calls, 1);
    EXPECT_EQ(manager.next_deadline_ms(), std::optional<std::int64_t>(35000));

    manager.poll(30000);
    EXPECT_EQ(manager.state(), ProcessState::Stopped);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_TRUE(manager.exit_status()->forced);
}

TEST(ProcessManager, PowerOffFailureLeavesTheProcessRunning) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    manager.set_power_off_request([](std::string& request_error) {
        request_error = "guest agent did not answer";
        return false;
    });

    EXPECT_FALSE(manager.stop(0, error));
    EXPECT_EQ(error, "guest agent did not answer");
    EXPECT_EQ(manager.state(), ProcessState::Running);
    EXPECT_EQ(view->last->terminate_calls, 0);
    EXPECT_EQ(manager.next_deadline_ms(), std::nullopt);

    ASSERT_TRUE(manager.force_stop(0, error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Killing);
}

TEST(ProcessManager, ForceKillTimeoutFailsAndReleasesTheLock) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    view->last->exit_on_terminate = false;

    ASSERT_TRUE(manager.force_stop(0, error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Killing);

    manager.poll(4999);
    EXPECT_EQ(manager.state(), ProcessState::Killing);

    manager.poll(5000);
    EXPECT_EQ(manager.state(), ProcessState::Failed);
    EXPECT_NE(manager.last_error().find("did not exit"), std::string::npos);
    EXPECT_EQ(manager.process_id(), 0U);
    EXPECT_FALSE(manager.exit_status().has_value());

    std::string lock_error;
    EXPECT_TRUE(FileLock::try_acquire(lock_path, lock_error) != nullptr) << lock_error;
}

TEST(ProcessManager, RestartStartsTheLastSpecAgain) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    const auto spec = qemu_spec();
    std::string error;

    ASSERT_TRUE(manager.start(spec, lock_path, error)) << error;
    const auto first_id = manager.process_id();

    EXPECT_FALSE(manager.restart(error));
    EXPECT_NE(error.find("only possible"), std::string::npos);

    ASSERT_TRUE(manager.stop(0, error)) << error;
    manager.poll(0);
    ASSERT_EQ(manager.state(), ProcessState::Stopped);

    ASSERT_TRUE(manager.restart(error)) << error;
    EXPECT_EQ(manager.state(), ProcessState::Running);
    EXPECT_NE(manager.process_id(), first_id);
    ASSERT_EQ(view->specs.size(), 2U);
    EXPECT_EQ(view->specs[1].argv, spec.argv);
}

TEST(ProcessManager, RestartWithoutAPreviousLaunchIsRefused) {
    Harness harness;
    std::string error;
    EXPECT_FALSE(harness.manager().restart(error));
    EXPECT_NE(error.find("no previous launch"), std::string::npos);
    EXPECT_EQ(harness.manager().state(), ProcessState::Idle);
}

TEST(ProcessManager, WaitFailureMarksTheManagerFailed) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    ASSERT_TRUE(manager.start(qemu_spec(), lock_path, error)) << error;
    view->last->wait_fails = true;
    view->last->wait_error = "wait handle was closed";

    manager.poll(0);
    EXPECT_EQ(manager.state(), ProcessState::Failed);
    EXPECT_NE(manager.last_error().find("wait handle was closed"), std::string::npos);
    EXPECT_EQ(manager.process_id(), 0U);
}

TEST(ProcessManager, StartAcceptsALaunchPlan) {
    TempDirectory directory;
    const auto lock_path = directory.path() / "instance.lock";
    Harness harness;
    auto& manager = harness.manager();
    auto* view = harness.view();
    std::string error;

    QemuLaunchPlan plan;
    plan.argv = {"qemu-system-x86_64.exe", "-accel", "tcg", "-smp", "4"};
    plan.accelerator = "tcg";

    ASSERT_TRUE(manager.start(plan, lock_path, error)) << error;
    ASSERT_EQ(view->specs.size(), 1U);
    EXPECT_EQ(view->specs[0].argv, plan.argv);

    ASSERT_TRUE(manager.stop(0, error)) << error;
    manager.poll(0);
    ASSERT_EQ(manager.state(), ProcessState::Stopped);

    QemuLaunchPlan empty;
    EXPECT_FALSE(manager.start(empty, lock_path, error));
    EXPECT_NE(error.find("no arguments"), std::string::npos);
}

#ifdef _WIN32

namespace {

std::string test_child_path() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer.data(),
                                              static_cast<DWORD>(buffer.size()));
    if (length == 0 || static_cast<std::size_t>(length) == buffer.size()) {
        return {};
    }
    buffer.resize(static_cast<std::size_t>(length));
    // CTest runs the test binary from its own directory, where the child
    // fixture is built next to it.
    const fs::path child = fs::path(buffer).parent_path() / L"veldroid_test_child.exe";
    std::error_code ec;
    if (!fs::is_regular_file(child, ec) || ec) {
        return {};
    }
    return child.string();
}

std::uint32_t wait_for_pid(const fs::path& path, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        std::ifstream stream(path);
        std::uint32_t pid = 0;
        if (stream >> pid && pid != 0) {
            return pid;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return 0;
}

bool process_alive(std::uint32_t pid) {
    const HANDLE handle = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE,
                                         static_cast<DWORD>(pid));
    if (handle == nullptr) {
        return false;
    }
    DWORD code = 0;
    const bool alive = ::GetExitCodeProcess(handle, &code) != FALSE && code == STILL_ACTIVE;
    ::CloseHandle(handle);
    return alive;
}

bool wait_for_process_death(std::uint32_t pid, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!process_alive(pid)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

} // namespace

TEST(ProcessManagerIntegration, ForcedStopKillsTheRealProcess) {
    const std::string child = test_child_path();
    if (child.empty()) {
        GTEST_SKIP() << "the child fixture executable was not found";
    }

    TempDirectory directory;
    const auto pid_file = directory.path() / "child.pid";
    const auto lock_path = directory.path() / "instance.lock";

    ProcessSpec spec;
    spec.argv = {child, "--pid-file", pid_file.string(), "--seconds", "60"};

    ProcessManager manager(make_platform_process_launcher());
    std::string error;
    ASSERT_TRUE(manager.start(spec, lock_path, error)) << error;

    const std::uint32_t pid = wait_for_pid(pid_file, std::chrono::milliseconds(5000));
    ASSERT_NE(pid, 0U);
    ASSERT_TRUE(process_alive(pid));

    ASSERT_TRUE(manager.force_stop(0, error)) << error;
    for (int attempt = 0; attempt < 600; ++attempt) {
        if (manager.state() != ProcessState::Killing) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        manager.poll(static_cast<std::int64_t>(attempt) * 10);
    }

    EXPECT_EQ(manager.state(), ProcessState::Stopped);
    ASSERT_TRUE(manager.exit_status().has_value());
    EXPECT_TRUE(manager.exit_status()->forced);
    EXPECT_TRUE(wait_for_process_death(pid, std::chrono::milliseconds(5000)));
}

TEST(ProcessManagerIntegration, DestroyingTheHandleKillsTheProcess) {
    const std::string child = test_child_path();
    if (child.empty()) {
        GTEST_SKIP() << "the child fixture executable was not found";
    }

    TempDirectory directory;
    const auto pid_file = directory.path() / "child.pid";

    ProcessSpec spec;
    spec.argv = {child, "--pid-file", pid_file.string(), "--seconds", "60"};

    std::uint32_t pid = 0;
    {
        auto launcher = make_platform_process_launcher();
        std::string error;
        const auto process = launcher->launch(spec, error);
        ASSERT_TRUE(process != nullptr) << error;

        pid = wait_for_pid(pid_file, std::chrono::milliseconds(5000));
        ASSERT_NE(pid, 0U);
        ASSERT_TRUE(process_alive(pid));
    }

    // Closing the job object must kill the child even though terminate() was
    // never called, which is what protects VelDroid against a service crash.
    EXPECT_TRUE(wait_for_process_death(pid, std::chrono::milliseconds(5000)));
}

#endif // _WIN32
