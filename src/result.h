// The Result struct is what every worker produces for its share of the files.
//
// It is deliberately a plain fixed-size struct (only numbers, no strings or
// vectors). That makes it safe to copy byte for byte, so the very same struct
// can travel through a pipe or sit in a shared memory slot.
#pragma once

#include <cstdint>
#include <string>
#include <type_traits>

#include "types.h"

struct Result {
    uint64_t files_processed = 0;
    uint64_t lines = 0;
    uint64_t words = 0;
    uint64_t chars = 0;
    uint64_t matching_lines = 0;  // search task
    uint64_t total_matches = 0;   // search task
    uint64_t errors = 0;          // files that could not be read
    double elapsed_ms = 0;        // time this worker spent

    // Add another result into this one. elapsed_ms keeps the maximum because
    // workers run at the same time, so the slowest one decides the total.
    void merge(const Result& other);
};

static_assert(std::is_trivially_copyable<Result>::value,
              "Result must be trivially copyable to be sent through pipes and shared memory");

// True when all the counters are equal (elapsed_ms is ignored on purpose).
bool same_counts(const Result& a, const Result& b);

// Print the counters in the format the tests also read back.
void print_result(const Result& r, TaskType task, const std::string& keyword);
