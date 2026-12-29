// The single process baseline. It is the ground truth that every parallel
// result is compared against, and the reference time for speedup.
#pragma once

#include <vector>

#include "file_scanner.h"
#include "result.h"
#include "tasks.h"

Result run_sequential(const std::vector<FileInfo>& files, const TaskConfig& cfg);
