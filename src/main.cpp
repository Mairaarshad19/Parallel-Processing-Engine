// Entry point of the Parallel Processing Engine.
#include <cstdio>
#include <string>
#include <vector>

#include "cli.h"
#include "file_scanner.h"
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

    if (opt.mode == Mode::Parallel || opt.benchmark) {
        // The parallel engines are added in the next phases.
        util::log_error("parallel mode is not implemented yet, use --mode sequential");
        return 2;
    }

    std::printf("Task:            %s\n", to_string(opt.task));
    std::printf("Directory:       %s (%zu files, %s)\n", opt.dir.c_str(), files.size(),
                util::human_bytes(total_size(files)).c_str());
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
    return 0;
}
