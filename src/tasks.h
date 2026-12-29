// The actual work: what a process does with its share of the files.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "file_scanner.h"
#include "result.h"
#include "types.h"

struct TaskConfig {
    TaskType type = TaskType::WordCount;
    std::string keyword;
    bool ignore_case = false;
};

// Runs the task over `files` and returns the combined counters.
//
// wordcount: lines = number of newline characters, words = runs of non-space
//            characters, chars = bytes. These match `wc -l -w -c`.
// search:    counts lines that contain the keyword and every (non-overlapping)
//            occurrence of it.
//
// A file that cannot be read adds 1 to `errors` and is otherwise skipped.
// `on_file_done` (optional) is called after each file; the shared memory engine
// uses it to update its progress counter.
Result run_task_on_files(const std::vector<FileInfo>& files, const TaskConfig& cfg,
                         const std::function<void()>& on_file_done = nullptr);
