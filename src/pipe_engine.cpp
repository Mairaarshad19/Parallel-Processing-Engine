// Parallel engine 1: fork() + one pipe per worker.
//
// Picture for 3 workers:
//
//               +--> child 0 --writes Result--> pipe 0 --+
//   parent -----+--> child 1 --writes Result--> pipe 1 --+--> parent reads all
//               +--> child 2 --writes Result--> pipe 2 --+      and merges them
//
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <exception>

#include "engine.h"
#include "util.h"

namespace {

// write() may write less than asked, so loop until everything is written.
bool write_all(int fd, const void* data, size_t len) {
    const char* p = static_cast<const char*>(data);
    size_t done = 0;
    while (done < len) {
        ssize_t w = write(fd, p + done, len - done);
        if (w > 0) {
            done += static_cast<size_t>(w);
        } else if (w < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

// read() may also return less than asked. Returns false on early end of data
// (the child died before sending everything) or when the parent is interrupted.
bool read_exact(int fd, void* data, size_t len) {
    char* p = static_cast<char*>(data);
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, p + got, len - got);
        if (r > 0) {
            got += static_cast<size_t>(r);
        } else if (r == 0) {
            return false;
        } else if (errno == EINTR) {
            if (util::g_interrupted) return false;
        } else {
            return false;
        }
    }
    return true;
}

void close_if_open(int& fd) {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

}  // namespace

ParallelOutcome run_pipe_engine(const std::vector<std::vector<FileInfo>>& groups,
                                const TaskConfig& cfg) {
    ParallelOutcome out;
    const size_t n = groups.size();
    if (n == 0) {
        out.ok = true;
        return out;
    }

    util::Timer timer;

    // 1. Create all pipes BEFORE forking, so parent and children both have them.
    //    fds[i][0] is the read end, fds[i][1] is the write end.
    std::vector<std::array<int, 2>> fds(n, std::array<int, 2>{-1, -1});
    auto close_all = [&]() {
        for (auto& p : fds) {
            close_if_open(p[0]);
            close_if_open(p[1]);
        }
    };
    for (size_t i = 0; i < n; ++i) {
        if (pipe(fds[i].data()) < 0) {
            out.error = "cannot create pipe: " + std::string(std::strerror(errno));
            close_all();
            return out;
        }
    }

    // Anything still sitting in a stdio buffer would be copied into every child
    // by fork() and printed several times, so flush first.
    std::fflush(stdout);
    std::fflush(stderr);

    // 2. Fork one child per group.
    std::vector<pid_t> pids;
    for (size_t i = 0; i < n; ++i) {
        pid_t pid = fork();
        if (pid < 0) {
            out.error = "fork failed: " + std::string(std::strerror(errno));
            terminate_children(pids);
            break;
        }

        if (pid == 0) {
            // ---- child process ----
            util::reset_signal_handlers_in_child();
            test_hook_worker_start(i);

            // The child only writes to its own pipe. Every other descriptor is
            // closed, otherwise the parent would never see end-of-file on a pipe
            // that some other child still holds open.
            for (size_t j = 0; j < n; ++j) {
                close(fds[j][0]);
                if (j != i) close(fds[j][1]);
            }

            int code = 0;
            try {
                Result r = run_task_on_files(groups[i], cfg);
                util::log_verbose("  worker %zu (pid %d): %zu files, %.1f ms", i,
                                  static_cast<int>(getpid()), groups[i].size(), r.elapsed_ms);
                if (!write_all(fds[i][1], &r, sizeof r)) code = 3;
            } catch (const std::exception& e) {
                std::fprintf(stderr, "worker %zu failed: %s\n", i, e.what());
                code = 2;
            }
            close(fds[i][1]);
            // _exit, not exit: skip atexit handlers and flushing of the parent's
            // stdio buffers that this process inherited.
            _exit(code);
        }

        // ---- parent process ----
        pids.push_back(pid);
        close_if_open(fds[i][1]);  // the parent never writes
    }

    const bool all_forked = (pids.size() == n);

    // 3. Read one Result from every pipe. The parent must read BEFORE waiting
    //    for the children: a child that fills a pipe blocks until someone reads it.
    //    (Our Result is tiny, but this is the safe order to remember.)
    out.per_worker.assign(all_forked ? n : 0, Result());
    bool read_ok = all_forked;
    for (size_t i = 0; i < pids.size(); ++i) {
        if (all_forked && !util::g_interrupted) {
            if (!read_exact(fds[i][0], &out.per_worker[i], sizeof(Result))) {
                if (!util::g_interrupted && out.error.empty())
                    out.error = "worker " + std::to_string(i) + " (pid " +
                                std::to_string(pids[i]) + ") did not send a complete result";
                read_ok = false;
            }
        }
        close_if_open(fds[i][0]);
    }
    if (util::g_interrupted) terminate_children(pids);
    close_all();

    // 4. Wait for every child (no zombies left behind) and check how it ended.
    for (size_t i = 0; i < pids.size(); ++i) {
        int status = 0;
        if (!wait_for_child(pids[i], status)) {
            if (out.error.empty()) out.error = "cannot wait for worker " + std::to_string(i);
            read_ok = false;
        } else if (!exited_cleanly(status) && !util::g_interrupted) {
            out.error = describe_exit(i, pids[i], status);  // more precise than "incomplete"
            read_ok = false;
        }
    }

    if (util::g_interrupted) {
        out.error = "interrupted";
        return out;
    }
    if (!read_ok) return out;

    // 5. Merge the partial results into the final answer.
    for (const Result& r : out.per_worker) out.merged.merge(r);
    out.total_ms = timer.elapsed_ms();
    out.ok = true;
    return out;
}
