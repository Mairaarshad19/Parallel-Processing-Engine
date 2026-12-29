#include "tasks.h"

#include <unistd.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "util.h"

namespace {

// Word count for one file. Reads the file in 64 KB blocks and walks over the
// bytes once: a newline adds a line, and the start of a run of non-space
// characters adds a word.
void wordcount_file(const std::string& path, Result& r) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        r.errors++;
        return;
    }

    static thread_local char buf[1 << 16];
    uint64_t lines = 0, words = 0, chars = 0;
    bool in_word = false;
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        chars += n;
        for (size_t i = 0; i < n; ++i) {
            unsigned char c = static_cast<unsigned char>(buf[i]);
            if (c == '\n') lines++;
            if (std::isspace(c)) {
                in_word = false;
            } else if (!in_word) {
                in_word = true;
                words++;
            }
        }
    }
    bool failed = std::ferror(f) != 0;
    std::fclose(f);

    if (failed) {
        r.errors++;
        return;
    }
    r.lines += lines;
    r.words += words;
    r.chars += chars;
    r.files_processed++;
}

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Keyword search for one file. `keyword` is already lower case when
// ignore_case is on.
void search_file(const std::string& path, const std::string& keyword, bool ignore_case,
                 Result& r) {
    std::ifstream in(path);
    if (!in) {
        r.errors++;
        return;
    }

    uint64_t lines = 0, matching = 0, matches = 0;
    std::string line;
    while (std::getline(in, line)) {
        lines++;
        const std::string hay = ignore_case ? to_lower(line) : std::move(line);
        uint64_t in_line = 0;
        size_t pos = 0;
        while ((pos = hay.find(keyword, pos)) != std::string::npos) {
            in_line++;
            pos += keyword.size();  // non-overlapping, like grep -o
        }
        if (in_line > 0) matching++;
        matches += in_line;
    }
    if (in.bad()) {
        r.errors++;
        return;
    }

    r.lines += lines;
    r.matching_lines += matching;
    r.total_matches += matches;
    r.files_processed++;
}

}  // namespace

Result run_task_on_files(const std::vector<FileInfo>& files, const TaskConfig& cfg,
                         const std::function<void()>& on_file_done) {
    util::Timer timer;
    Result r;
    const std::string keyword = cfg.ignore_case ? to_lower(cfg.keyword) : cfg.keyword;

    // Test hook: PPE_TEST_DELAY_MS makes every file take that many extra
    // milliseconds, so the test script has time to press "Ctrl+C" mid run.
    const char* delay_env = std::getenv("PPE_TEST_DELAY_MS");
    const useconds_t delay_us = delay_env ? static_cast<useconds_t>(std::atoi(delay_env)) * 1000 : 0;

    for (const FileInfo& file : files) {
        // In a normal run this flag only changes in the parent process, so the
        // sequential runner can stop early on Ctrl+C. Workers use default signal
        // handling and are simply killed.
        if (util::g_interrupted) break;

        if (cfg.type == TaskType::WordCount)
            wordcount_file(file.path, r);
        else
            search_file(file.path, keyword, cfg.ignore_case, r);

        if (on_file_done) on_file_done();
        if (delay_us > 0) usleep(delay_us);
    }

    r.elapsed_ms = timer.elapsed_ms();
    return r;
}
