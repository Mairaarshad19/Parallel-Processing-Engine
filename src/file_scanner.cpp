#include "file_scanner.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "util.h"

namespace fs = std::filesystem;

bool scan_directory(const std::string& dir, std::vector<FileInfo>& out, std::string& err) {
    out.clear();
    std::error_code ec;

    if (!fs::exists(dir, ec)) {
        err = "directory '" + dir + "' does not exist";
        return false;
    }
    if (!fs::is_directory(dir, ec)) {
        err = "'" + dir + "' is not a directory";
        return false;
    }

    // skip_permission_denied: a folder we cannot enter is skipped, not fatal.
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;
    if (ec) {
        err = "cannot read directory '" + dir + "': " + ec.message();
        return false;
    }

    while (it != end) {
        std::error_code entry_ec;
        const fs::directory_entry& entry = *it;
        if (entry.is_regular_file(entry_ec) && !entry_ec && entry.path().extension() == ".txt") {
            FileInfo info;
            info.path = entry.path().string();
            std::error_code size_ec;
            uintmax_t sz = entry.file_size(size_ec);
            info.size = size_ec ? 0 : static_cast<uint64_t>(sz);
            out.push_back(std::move(info));
        }
        it.increment(ec);
        if (ec) {
            util::log_warning("stopped scanning early: " + ec.message());
            break;
        }
    }

    std::sort(out.begin(), out.end(),
              [](const FileInfo& a, const FileInfo& b) { return a.path < b.path; });
    return true;
}

uint64_t total_size(const std::vector<FileInfo>& files) {
    uint64_t sum = 0;
    for (const FileInfo& f : files) sum += f.size;
    return sum;
}
