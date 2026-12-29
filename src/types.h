// Small enums shared by the whole program.
#pragma once

enum class TaskType { WordCount, Search };
enum class Mode { Sequential, Parallel };
enum class Ipc { Pipe, Shm };
enum class PartitionStrategy { Count, Size };

inline const char* to_string(TaskType t) {
    return t == TaskType::WordCount ? "wordcount" : "search";
}
inline const char* to_string(Mode m) {
    return m == Mode::Sequential ? "sequential" : "parallel";
}
inline const char* to_string(Ipc i) {
    return i == Ipc::Pipe ? "pipe" : "shm";
}
inline const char* to_string(PartitionStrategy p) {
    return p == PartitionStrategy::Count ? "count" : "size";
}
