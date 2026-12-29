// Timer, logging and signal helpers.
#pragma once

#include <chrono>
#include <csignal>
#include <cstdint>
#include <string>

namespace util {

// Measures elapsed wall clock time. steady_clock never jumps backwards, which
// is what we want for benchmarking.
class Timer {
public:
    Timer() { reset(); }
    void reset() { start_ = std::chrono::steady_clock::now(); }
    double elapsed_ms() const {
        std::chrono::duration<double, std::milli> d = std::chrono::steady_clock::now() - start_;
        return d.count();
    }

private:
    std::chrono::steady_clock::time_point start_;
};

// Set by --verbose. log_verbose only prints when this is true.
extern bool g_verbose;

void log_verbose(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void log_warning(const std::string& msg);
void log_error(const std::string& msg);

// Set to 1 by the SIGINT/SIGTERM handler. The parent process checks it in its
// loops so it can stop the children and clean up instead of dying halfway.
extern volatile sig_atomic_t g_interrupted;

void install_signal_handlers();
void reset_signal_handlers_in_child();

std::string human_bytes(uint64_t bytes);

}  // namespace util
