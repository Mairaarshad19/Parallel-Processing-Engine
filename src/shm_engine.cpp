// Parallel engine 2: fork() + POSIX shared memory + a semaphore.
//
// Layout of the shared memory region:
//
//   +----------------------------+--------+--------+-----+----------+
//   | header: semaphore,         | slot 0 | slot 1 | ... | slot n-1 |
//   |  files_done, workers_done  | Result | Result |     | Result   |
//   +----------------------------+--------+--------+-----+----------+
//
// Every worker writes its final Result only into its OWN slot, so the results
// need no locking. The header counter files_done is different: all workers add
// to it, so each update is a critical section protected by the semaphore.
#include <fcntl.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <exception>

#include "engine.h"
#include "util.h"

namespace {

struct ShmHeader {
    sem_t lock;            // process-shared semaphore (sem_init with pshared = 1)
    uint64_t files_done;   // total files finished by all workers
    uint64_t workers_done; // workers that stored their final result
};

size_t slots_offset() {
    const size_t a = alignof(Result);
    return (sizeof(ShmHeader) + a - 1) / a * a;
}

// sem_wait can be interrupted by a signal; just try again.
void sem_lock(sem_t* s) {
    while (sem_wait(s) == -1 && errno == EINTR) {
    }
}
void sem_unlock(sem_t* s) { sem_post(s); }

// Owns the shared memory region. The destructor always cleans up, so the region
// is removed even when the run ends early (error or Ctrl+C).
class ShmRegion {
public:
    explicit ShmRegion(size_t workers) : workers_(workers) {
        static int counter = 0;
        name_ = "/ppe_" + std::to_string(getpid()) + "_" + std::to_string(counter++);
        size_ = slots_offset() + workers * sizeof(Result);

        // O_EXCL: fail instead of silently reusing a leftover region.
        int fd = shm_open(name_.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd < 0) {
            error_ = std::string("shm_open failed: ") + std::strerror(errno);
            return;
        }
        created_ = true;
        if (ftruncate(fd, static_cast<off_t>(size_)) < 0) {  // also zero-fills the region
            error_ = std::string("ftruncate failed: ") + std::strerror(errno);
            close(fd);
            return;
        }
        void* p = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);  // the mapping stays valid after closing the descriptor
        if (p == MAP_FAILED) {
            error_ = std::string("mmap failed: ") + std::strerror(errno);
            return;
        }
        base_ = p;
        // pshared = 1: the semaphore is shared between processes. Initial value 1
        // makes it work like a lock.
        if (sem_init(&header()->lock, 1, 1) < 0) {
            error_ = std::string("sem_init failed: ") + std::strerror(errno);
            return;
        }
        sem_ready_ = true;
    }

    ~ShmRegion() {
        if (sem_ready_) sem_destroy(&header()->lock);
        if (base_) munmap(base_, size_);
        if (created_) shm_unlink(name_.c_str());
    }

    ShmRegion(const ShmRegion&) = delete;
    ShmRegion& operator=(const ShmRegion&) = delete;

    bool ok() const { return sem_ready_; }
    const std::string& error() const { return error_; }
    ShmHeader* header() const { return static_cast<ShmHeader*>(base_); }
    char* slot(size_t i) const {
        return static_cast<char*>(base_) + slots_offset() + i * sizeof(Result);
    }

private:
    size_t workers_;
    std::string name_;
    size_t size_ = 0;
    void* base_ = nullptr;
    bool created_ = false;
    bool sem_ready_ = false;
    std::string error_;
};

}  // namespace

ParallelOutcome run_shm_engine(const std::vector<std::vector<FileInfo>>& groups,
                               const TaskConfig& cfg) {
    ParallelOutcome out;
    const size_t n = groups.size();
    if (n == 0) {
        out.ok = true;
        return out;
    }

    util::Timer timer;
    ShmRegion region(n);
    if (!region.ok()) {
        out.error = region.error();
        return out;
    }
    ShmHeader* hdr = region.header();

    uint64_t total_files = 0;
    for (const auto& g : groups) total_files += g.size();

    std::fflush(stdout);
    std::fflush(stderr);

    std::vector<pid_t> pids;
    for (size_t i = 0; i < n; ++i) {
        pid_t pid = fork();
        if (pid < 0) {
            out.error = "fork failed: " + std::string(std::strerror(errno));
            terminate_children(pids);
            break;
        }

        if (pid == 0) {
            // ---- child process: it already has the mapping, fork copied it ----
            util::reset_signal_handlers_in_child();
            test_hook_worker_start(i);

            int code = 0;
            try {
                Result r = run_task_on_files(groups[i], cfg, [hdr]() {
                    // Critical section: many workers add to the same counter.
                    sem_lock(&hdr->lock);
                    hdr->files_done++;
                    sem_unlock(&hdr->lock);
                });
                // Own slot only, so no lock is needed for the result itself.
                std::memcpy(region.slot(i), &r, sizeof r);
                sem_lock(&hdr->lock);
                hdr->workers_done++;
                sem_unlock(&hdr->lock);
                util::log_verbose("  worker %zu (pid %d): %zu files, %.1f ms", i,
                                  static_cast<int>(getpid()), groups[i].size(), r.elapsed_ms);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "worker %zu failed: %s\n", i, e.what());
                code = 2;
            }
            // _exit: do not run the destructor of `region` here, the parent owns it.
            _exit(code);
        }
        pids.push_back(pid);
    }

    // Wait for the children. With --verbose the parent polls so it can show a
    // progress line from the shared counter; otherwise it simply blocks.
    std::vector<int> status(pids.size(), 0);
    bool wait_failed = false;
    if (util::g_verbose && pids.size() == n) {
        std::vector<bool> reaped(n, false);
        size_t remaining = n;
        uint64_t shown = ~0ULL;
        while (remaining > 0) {
            if (util::g_interrupted) terminate_children(pids);
            for (size_t i = 0; i < n; ++i) {
                if (reaped[i]) continue;
                int st = 0;
                pid_t r = waitpid(pids[i], &st, WNOHANG);
                if (r == pids[i]) {
                    status[i] = st;
                    reaped[i] = true;
                    --remaining;
                } else if (r < 0 && errno != EINTR) {
                    reaped[i] = true;
                    --remaining;
                    wait_failed = true;
                }
            }
            // The parent only reads the counter (no lock). If a worker were killed
            // while holding the semaphore, taking it here could block forever.
            uint64_t done = __atomic_load_n(&hdr->files_done, __ATOMIC_RELAXED);
            if (done != shown) {
                std::fprintf(stderr, "  progress: %llu/%llu files done\n",
                             static_cast<unsigned long long>(done),
                             static_cast<unsigned long long>(total_files));
                shown = done;
            }
            if (remaining > 0) usleep(20000);
        }
    } else {
        if (util::g_interrupted) terminate_children(pids);
        for (size_t i = 0; i < pids.size(); ++i)
            if (!wait_for_child(pids[i], status[i])) wait_failed = true;
    }

    if (util::g_interrupted) {
        out.error = "interrupted";
        return out;  // ~ShmRegion removes the shared memory
    }
    if (pids.size() != n) return out;  // fork failed, error already set
    if (wait_failed) {
        out.error = "cannot wait for a worker process";
        return out;
    }
    for (size_t i = 0; i < n; ++i) {
        if (!exited_cleanly(status[i])) {
            out.error = describe_exit(i, pids[i], status[i]);
            return out;
        }
    }
    if (hdr->workers_done != n) {
        out.error = "only " + std::to_string(hdr->workers_done) + " of " + std::to_string(n) +
                    " workers stored a result";
        return out;
    }

    // All children are gone, so reading the slots now is safe.
    out.per_worker.resize(n);
    for (size_t i = 0; i < n; ++i) {
        std::memcpy(&out.per_worker[i], region.slot(i), sizeof(Result));
        out.merged.merge(out.per_worker[i]);
    }
    out.total_ms = timer.elapsed_ms();
    out.ok = true;
    return out;
}
