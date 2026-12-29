#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <string>

#include "engine.h"
#include "util.h"

void terminate_children(const std::vector<pid_t>& pids) {
    for (pid_t p : pids)
        if (p > 0) kill(p, SIGTERM);
}

bool wait_for_child(pid_t pid, int& status) {
    while (true) {
        pid_t r = waitpid(pid, &status, 0);
        if (r == pid) return true;
        if (r < 0 && errno == EINTR) {
            // Ctrl+C arrived while waiting: make sure this child really stops.
            if (util::g_interrupted) kill(pid, SIGTERM);
            continue;
        }
        return false;
    }
}

std::string describe_exit(size_t worker, pid_t pid, int status) {
    std::string who = "worker " + std::to_string(worker) + " (pid " + std::to_string(pid) + ") ";
    if (WIFEXITED(status)) return who + "exited with code " + std::to_string(WEXITSTATUS(status));
    if (WIFSIGNALED(status)) return who + "was killed by signal " + std::to_string(WTERMSIG(status));
    return who + "ended in an unknown way";
}

bool exited_cleanly(int status) { return WIFEXITED(status) && WEXITSTATUS(status) == 0; }

void test_hook_worker_start(size_t index) {
    const char* v = std::getenv("PPE_TEST_CRASH_WORKER");
    if (v && std::to_string(index) == v) _exit(7);
}
