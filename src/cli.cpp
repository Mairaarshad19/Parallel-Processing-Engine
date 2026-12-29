#include "cli.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace {

const int kMaxProcs = 64;

bool parse_int(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (*end != '\0' || v < -1000000 || v > 1000000) return false;
    out = static_cast<int>(v);
    return true;
}

bool parse_procs_list(const std::string& s, std::vector<int>& out) {
    out.clear();
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) {
        int v;
        if (!parse_int(item, v) || v < 1 || v > kMaxProcs) return false;
        out.push_back(v);
    }
    return !out.empty();
}

}  // namespace

void print_usage(const char* program) {
    std::printf(
        "Parallel Processing Engine\n"
        "Splits a job over many .txt files across several child processes.\n\n"
        "Usage:\n"
        "  %s --task <wordcount|search> --dir <path> [options]\n\n"
        "Options:\n"
        "  --task <name>          wordcount or search (required)\n"
        "  --dir <path>           folder with .txt files, scanned recursively (required)\n"
        "  --keyword <text>       keyword for the search task (required for search)\n"
        "  --ignore-case          case-insensitive search\n"
        "  --procs <N>            number of worker processes, 1 to 64 (default 4)\n"
        "  --ipc <pipe|shm>       how workers send results back (default pipe)\n"
        "  --partition <count|size>  how files are split between workers (default size)\n"
        "  --mode <sequential|parallel>  default parallel\n"
        "  --verify               also run sequentially and compare (exit code 3 on mismatch)\n"
        "  --benchmark            run the full benchmark instead of a single run\n"
        "  --procs-list <list>    process counts for the benchmark, e.g. 1,2,4,8 (default)\n"
        "  --repeats <N>          timed runs per configuration in the benchmark (default 5)\n"
        "  --csv <path>           raw benchmark CSV (default results/benchmark.csv);\n"
        "                         the summary goes to the same name with _summary.csv\n"
        "  --verbose              show per-process details\n"
        "  --help                 show this text\n\n"
        "Examples:\n"
        "  %s --task wordcount --dir data --procs 4 --ipc pipe\n"
        "  %s --task search --dir data --keyword error --procs 8 --ipc shm --verbose\n"
        "  %s --task wordcount --dir data --benchmark\n\n"
        "Exit codes: 0 ok, 1 bad arguments, 2 runtime error, 3 verification failed.\n",
        program, program, program, program);
}

ParseStatus parse_args(int argc, char** argv, Options& opt, std::string& err) {
    bool dir_set = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];

        // Returns the value that follows an option, or sets an error.
        auto value = [&](std::string& out) -> bool {
            if (i + 1 >= argc) {
                err = "option " + a + " needs a value";
                return false;
            }
            out = argv[++i];
            return true;
        };

        std::string v;
        if (a == "--help" || a == "-h") {
            return ParseStatus::Help;
        } else if (a == "--task") {
            if (!value(v)) return ParseStatus::Error;
            if (v == "wordcount") opt.task = TaskType::WordCount;
            else if (v == "search") opt.task = TaskType::Search;
            else { err = "unknown task '" + v + "' (use wordcount or search)"; return ParseStatus::Error; }
            opt.task_set = true;
        } else if (a == "--dir") {
            if (!value(opt.dir)) return ParseStatus::Error;
            dir_set = true;
        } else if (a == "--keyword") {
            if (!value(opt.keyword)) return ParseStatus::Error;
        } else if (a == "--ignore-case") {
            opt.ignore_case = true;
        } else if (a == "--procs") {
            if (!value(v)) return ParseStatus::Error;
            if (!parse_int(v, opt.procs) || opt.procs < 1 || opt.procs > kMaxProcs) {
                err = "--procs must be a number from 1 to 64";
                return ParseStatus::Error;
            }
        } else if (a == "--ipc") {
            if (!value(v)) return ParseStatus::Error;
            if (v == "pipe") opt.ipc = Ipc::Pipe;
            else if (v == "shm") opt.ipc = Ipc::Shm;
            else { err = "unknown ipc method '" + v + "' (use pipe or shm)"; return ParseStatus::Error; }
        } else if (a == "--partition") {
            if (!value(v)) return ParseStatus::Error;
            if (v == "count") opt.partition = PartitionStrategy::Count;
            else if (v == "size") opt.partition = PartitionStrategy::Size;
            else { err = "unknown partition '" + v + "' (use count or size)"; return ParseStatus::Error; }
        } else if (a == "--mode") {
            if (!value(v)) return ParseStatus::Error;
            if (v == "sequential") opt.mode = Mode::Sequential;
            else if (v == "parallel") opt.mode = Mode::Parallel;
            else { err = "unknown mode '" + v + "' (use sequential or parallel)"; return ParseStatus::Error; }
        } else if (a == "--verify") {
            opt.verify = true;
        } else if (a == "--benchmark") {
            opt.benchmark = true;
        } else if (a == "--procs-list") {
            if (!value(v)) return ParseStatus::Error;
            if (!parse_procs_list(v, opt.procs_list)) {
                err = "--procs-list must look like 1,2,4,8 (each from 1 to 64)";
                return ParseStatus::Error;
            }
        } else if (a == "--repeats") {
            if (!value(v)) return ParseStatus::Error;
            if (!parse_int(v, opt.repeats) || opt.repeats < 1) {
                err = "--repeats must be a number of at least 1";
                return ParseStatus::Error;
            }
        } else if (a == "--csv") {
            if (!value(opt.csv)) return ParseStatus::Error;
        } else if (a == "--verbose") {
            opt.verbose = true;
        } else {
            err = "unknown option '" + a + "'";
            return ParseStatus::Error;
        }
    }

    if (!opt.task_set) { err = "--task is required"; return ParseStatus::Error; }
    if (!dir_set) { err = "--dir is required"; return ParseStatus::Error; }
    if (opt.task == TaskType::Search && opt.keyword.empty()) {
        err = "the search task needs --keyword";
        return ParseStatus::Error;
    }
    return ParseStatus::Ok;
}
