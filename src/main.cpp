// Entry point of the Parallel Processing Engine.
#include <cstdio>
#include <string>
#include <vector>

#include "cli.h"
#include "engine.h"
#include "file_scanner.h"
#include "partitioner.h"
#include "result.h"
#include "sequential_runner.h"
#include "tasks.h"
#include "util.h"

int main(int argc, char** argv) {
    Options opt;
    std::string err;

    switch (parse_args(argc, argv, opt, err)) {
        case ParseStatus::Help:
            print_usage(argv[0]);
            return 0;
        case ParseStatus::Error:
            util::log_error(err);
            std::fprintf(stderr, "Try '%s --help' for usage.\n", argv[0]);
            return 1;
        case ParseStatus::Ok:
            break;
    }

    util::g_verbose = opt.verbose;
    util::install_signal_handlers();

    // Step 1: find the files. The scan time is reported but not part of the
    // compared run time.
    util::Timer scan_timer;
    std::vector<FileInfo> files;
    if (!scan_directory(opt.dir, files, err)) {
        util::log_error(err);
        return 2;
    }
    const double scan_ms = scan_timer.elapsed_ms();
    if (files.empty()) util::log_warning("no .txt files found in '" + opt.dir + "'");

    TaskConfig cfg;
    cfg.type = opt.task;
    cfg.keyword = opt.keyword;
    cfg.ignore_case = opt.ignore_case;

    if (opt.benchmark) {
        util::log_error("--benchmark is not implemented yet");
        return 2;
    }

    std::printf("Task:            %s\n", to_string(opt.task));
    std::printf("Directory:       %s (%zu files, %s)\n", opt.dir.c_str(), files.size(),
                util::human_bytes(total_size(files)).c_str());

    // ---- sequential mode: one process does everything ----
    if (opt.mode == Mode::Sequential) {
        std::printf("Mode:            sequential (1 process)\n");
        std::printf("------------------------------------------\n");
        Result r = run_sequential(files, cfg);
        if (util::g_interrupted) {
            util::log_error("interrupted");
            return 2;
        }
        print_result(r, opt.task, opt.keyword);
        std::printf("------------------------------------------\n");
        std::printf("Sequential time: %.2f ms (scan time: %.2f ms)\n", r.elapsed_ms, scan_ms);
        if (r.errors > 0) util::log_warning(std::to_string(r.errors) + " file(s) could not be read");
        return 0;
    }

    // ---- parallel mode ----
    auto groups = partition_files(files, opt.procs, opt.partition);
    std::printf("Mode:            parallel (ipc=%s, partition=%s)\n", to_string(opt.ipc),
                to_string(opt.partition));
    if (groups.size() < static_cast<size_t>(opt.procs) && !files.empty())
        std::printf("Workers:         %zu (only %zu files, so fewer than the %d requested)\n",
                    groups.size(), files.size(), opt.procs);
    else
        std::printf("Workers:         %zu\n", groups.size());
    std::printf("------------------------------------------\n");

    ParallelOutcome po;
    if (opt.ipc == Ipc::Pipe) {
        po = run_pipe_engine(groups, cfg);
    } else {
        po = run_shm_engine(groups, cfg);
    }
    if (!po.ok) {
        util::log_error(po.error);
        return 2;
    }

    print_result(po.merged, opt.task, opt.keyword);
    std::printf("------------------------------------------\n");
    std::printf("Parallel time:   %.2f ms (scan time: %.2f ms)\n", po.total_ms, scan_ms);
    if (po.merged.errors > 0)
        util::log_warning(std::to_string(po.merged.errors) + " file(s) could not be read");

    if (opt.verify) {
        // Run the same job in one process and compare every counter.
        Result seq = run_sequential(files, cfg);
        std::printf("Sequential time: %.2f ms\n", seq.elapsed_ms);
        if (po.total_ms > 0) std::printf("Speedup:         %.2fx\n", seq.elapsed_ms / po.total_ms);
        if (same_counts(po.merged, seq)) {
            std::printf("Verification:    PASS (parallel result equals sequential result)\n");
        } else {
            std::printf("Verification:    FAIL (parallel result differs from sequential result)\n");
            return 3;
        }
    }
    return 0;
}
