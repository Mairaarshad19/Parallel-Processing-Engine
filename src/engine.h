// The parallel engines. Each one forks one child process per group of files,
// lets every child run the task on its group, and collects the results.
#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

#include "file_scanner.h"
#include "result.h"
#include "tasks.h"

struct ParallelOutcome {
    bool ok = false;           // false if any worker failed or the run was interrupted
    std::string error;         // explanation when ok is false
    Result merged;             // sum of all worker results
    std::vector<Result> per_worker;
    double total_ms = 0;       // from just before the first fork() until results are merged
};

// Workers send their Result back through one pipe each.
ParallelOutcome run_pipe_engine(const std::vector<std::vector<FileInfo>>& groups,
                                const TaskConfig& cfg);

// Workers write their Result into their own slot of a POSIX shared memory region.
// A process-shared semaphore protects the shared "files done" progress counter.
ParallelOutcome run_shm_engine(const std::vector<std::vector<FileInfo>>& groups,
                               const TaskConfig& cfg);

// ---- helpers shared by the engines (engine_common.cpp) ----

// Sends SIGTERM to every child that was started.
void terminate_children(const std::vector<pid_t>& pids);

// Blocks until `pid` has ended and stores its wait status. Returns false if the
// child cannot be waited for. If the parent is interrupted meanwhile, the child is
// terminated so the wait cannot hang.
bool wait_for_child(pid_t pid, int& status);

// "worker 2 (pid 4211) exited with code 7", or "... was killed by signal 9".
std::string describe_exit(size_t worker, pid_t pid, int status);

// True if the child ended normally with exit code 0.
bool exited_cleanly(int status);

// Test hook: if the environment variable PPE_TEST_CRASH_WORKER equals this
// worker's index, the worker exits at once with code 7 and sends nothing.
// Used by the test script to check that the parent notices a failed worker.
void test_hook_worker_start(size_t index);
