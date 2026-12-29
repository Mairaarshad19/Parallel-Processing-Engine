// Command line parsing.
#pragma once

#include <string>
#include <vector>

#include "types.h"

struct Options {
    TaskType task = TaskType::WordCount;
    bool task_set = false;
    std::string dir;
    std::string keyword;
    bool ignore_case = false;
    int procs = 4;
    Ipc ipc = Ipc::Pipe;
    PartitionStrategy partition = PartitionStrategy::Size;
    Mode mode = Mode::Parallel;
    bool verify = false;
    bool benchmark = false;
    std::vector<int> procs_list = {1, 2, 4, 8};
    int repeats = 5;
    std::string csv = "results/benchmark.csv";
    bool verbose = false;
};

enum class ParseStatus { Ok, Help, Error };

// Fills `opt`. On Error, `err` holds a message for the user.
ParseStatus parse_args(int argc, char** argv, Options& opt, std::string& err);

void print_usage(const char* program);
