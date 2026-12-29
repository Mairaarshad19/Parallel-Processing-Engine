// Finds the .txt files that a run will work on.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct FileInfo {
    std::string path;
    uint64_t size = 0;  // bytes, used to balance the work between workers
};

// Scans `dir` recursively and collects every regular file ending in .txt.
// The list is sorted by path so every run sees the files in the same order.
// Returns false and fills `err` if the directory does not exist or is not a folder.
bool scan_directory(const std::string& dir, std::vector<FileInfo>& out, std::string& err);

uint64_t total_size(const std::vector<FileInfo>& files);
