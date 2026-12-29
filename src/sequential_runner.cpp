#include "sequential_runner.h"

Result run_sequential(const std::vector<FileInfo>& files, const TaskConfig& cfg) {
    // One process, one loop over all files. elapsed_ms is set by the task runner.
    return run_task_on_files(files, cfg);
}
