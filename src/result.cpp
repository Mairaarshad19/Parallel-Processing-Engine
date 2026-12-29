#include "result.h"

#include <algorithm>
#include <cstdio>

void Result::merge(const Result& other) {
    files_processed += other.files_processed;
    lines += other.lines;
    words += other.words;
    chars += other.chars;
    matching_lines += other.matching_lines;
    total_matches += other.total_matches;
    errors += other.errors;
    elapsed_ms = std::max(elapsed_ms, other.elapsed_ms);
}

bool same_counts(const Result& a, const Result& b) {
    return a.files_processed == b.files_processed && a.lines == b.lines &&
           a.words == b.words && a.chars == b.chars &&
           a.matching_lines == b.matching_lines &&
           a.total_matches == b.total_matches && a.errors == b.errors;
}

static unsigned long long u(uint64_t v) { return static_cast<unsigned long long>(v); }

void print_result(const Result& r, TaskType task, const std::string& keyword) {
    std::printf("Files processed: %llu\n", u(r.files_processed));
    if (task == TaskType::WordCount) {
        std::printf("Lines:           %llu\n", u(r.lines));
        std::printf("Words:           %llu\n", u(r.words));
        std::printf("Characters:      %llu\n", u(r.chars));
    } else {
        std::printf("Keyword:         %s\n", keyword.c_str());
        std::printf("Lines scanned:   %llu\n", u(r.lines));
        std::printf("Matching lines:  %llu\n", u(r.matching_lines));
        std::printf("Total matches:   %llu\n", u(r.total_matches));
    }
    std::printf("Read errors:     %llu\n", u(r.errors));
}
