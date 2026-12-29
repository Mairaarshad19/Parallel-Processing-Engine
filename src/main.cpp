// Entry point of the Parallel Processing Engine.
#include <cstdio>
#include <string>

#include "cli.h"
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

    // The engines are added in the next phases.
    std::printf("Arguments are valid (task=%s, dir=%s, procs=%d, ipc=%s).\n", to_string(opt.task),
                opt.dir.c_str(), opt.procs, to_string(opt.ipc));
    std::printf("Nothing to run yet: the engines are not implemented.\n");
    return 0;
}
