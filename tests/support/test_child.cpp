#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

std::string argument_value(int argc, char** argv, const std::string& name) {
    for (int index = 1; index + 1 < argc; ++index) {
        if (name == argv[index]) {
            return argv[index + 1];
        }
    }
    return {};
}

std::int64_t current_process_id() {
#ifdef _WIN32
    return static_cast<std::int64_t>(::_getpid());
#else
    return static_cast<std::int64_t>(::getpid());
#endif
}

} // namespace

/// Test fixture used by the Windows process-manager integration tests. It
/// writes its own PID so the parent can prove the process died, then sleeps.
int main(int argc, char** argv) {
    const std::string pid_file = argument_value(argc, argv, "--pid-file");
    if (pid_file.empty()) {
        return 2;
    }

    int seconds = 60;
    const std::string seconds_text = argument_value(argc, argv, "--seconds");
    if (!seconds_text.empty()) {
        seconds = std::atoi(seconds_text.c_str());
        if (seconds <= 0) {
            return 2;
        }
    }

    std::ofstream stream(pid_file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return 3;
    }
    stream << current_process_id() << "\n";
    stream.flush();
    if (!stream) {
        return 3;
    }

    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    return 0;
}
