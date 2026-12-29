// Benchmark mode: times the sequential baseline and both parallel engines for
// several process counts, repeats every measurement, and writes CSV files.
#pragma once

#include <vector>

#include "cli.h"
#include "file_scanner.h"
#include "tasks.h"

// Returns the program exit code: 0 ok, 2 runtime error or interrupted,
// 3 if any parallel result differed from the sequential result.
int run_benchmark(const Options& opt, const std::vector<FileInfo>& files, const TaskConfig& cfg);
