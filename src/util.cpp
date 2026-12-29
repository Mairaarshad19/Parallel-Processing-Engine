#include "util.h"

#include <cstdarg>
#include <cstdio>

namespace util {

bool g_verbose = false;
volatile sig_atomic_t g_interrupted = 0;

void log_verbose(const char* fmt, ...) {
    if (!g_verbose) return;
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

void log_warning(const std::string& msg) {
    std::fprintf(stderr, "ppe: warning: %s\n", msg.c_str());
}

void log_error(const std::string& msg) {
    std::fprintf(stderr, "ppe: error: %s\n", msg.c_str());
}

static void on_signal(int) { g_interrupted = 1; }

void install_signal_handlers() {
    struct sigaction sa;
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    // No SA_RESTART on purpose: a blocking read() or waitpid() must return
    // with EINTR so the parent notices the interrupt right away.
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

void reset_signal_handlers_in_child() {
    // A forked child inherits the parent's handlers. Children should simply
    // die when they receive SIGINT or SIGTERM.
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
}

std::string human_bytes(uint64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    double v = static_cast<double>(bytes);
    int i = 0;
    while (v >= 1024.0 && i < 3) {
        v /= 1024.0;
        ++i;
    }
    char buf[32];
    if (i == 0)
        std::snprintf(buf, sizeof buf, "%llu B", static_cast<unsigned long long>(bytes));
    else
        std::snprintf(buf, sizeof buf, "%.1f %s", v, units[i]);
    return buf;
}

}  // namespace util
