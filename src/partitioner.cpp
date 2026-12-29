#include "partitioner.h"

#include <algorithm>
#include <cstddef>

namespace {

std::vector<std::vector<FileInfo>> partition_by_count(const std::vector<FileInfo>& files,
                                                      size_t groups) {
    std::vector<std::vector<FileInfo>> result(groups);
    for (size_t i = 0; i < files.size(); ++i) result[i % groups].push_back(files[i]);
    return result;
}

// Greedy "largest first" balancing. Sorting by size (biggest first) and always
// giving the next file to the least loaded worker keeps the byte totals close.
std::vector<std::vector<FileInfo>> partition_by_size(const std::vector<FileInfo>& files,
                                                     size_t groups) {
    std::vector<size_t> order(files.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    // stable_sort + path as tie breaker: the same input always gives the same split.
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (files[a].size != files[b].size) return files[a].size > files[b].size;
        return files[a].path < files[b].path;
    });

    std::vector<std::vector<FileInfo>> result(groups);
    std::vector<uint64_t> load(groups, 0);
    for (size_t idx : order) {
        size_t lightest = 0;
        for (size_t g = 1; g < groups; ++g)
            if (load[g] < load[lightest]) lightest = g;
        result[lightest].push_back(files[idx]);
        load[lightest] += files[idx].size;
    }
    return result;
}

}  // namespace

std::vector<std::vector<FileInfo>> partition_files(const std::vector<FileInfo>& files,
                                                   int workers, PartitionStrategy strategy) {
    if (files.empty() || workers < 1) return {};
    const size_t groups = std::min(static_cast<size_t>(workers), files.size());

    if (strategy == PartitionStrategy::Count) return partition_by_count(files, groups);
    return partition_by_size(files, groups);
}
