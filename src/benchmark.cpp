#include "benchmark.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "engine.h"
#include "partitioner.h"
#include "sequential_runner.h"
#include "util.h"

namespace {

struct Stats {
    double mean = 0, stddev = 0, min = 0, max = 0;
};

Stats compute_stats(const std::vector<double>& v) {
    Stats s;
    if (v.empty()) return s;
    s.min = s.max = v[0];
    double sum = 0;
    for (double x : v) {
        sum += x;
        if (x < s.min) s.min = x;
        if (x > s.max) s.max = x;
    }
    s.mean = sum / static_cast<double>(v.size());
    if (v.size() > 1) {  // sample standard deviation (divide by n - 1)
        double sq = 0;
        for (double x : v) sq += (x - s.mean) * (x - s.mean);
        s.stddev = std::sqrt(sq / static_cast<double>(v.size() - 1));
    }
    return s;
}

struct RawRow {
    std::string ipc;
    std::string partition;
    int procs;
    int run;
    double time_ms;
    bool correct;
};

struct SummaryRow {
    std::string ipc;
    std::string partition;
    int procs;
    Stats stats;
    double speedup;
    double efficiency;
    bool correct;
};

std::string summary_path(const std::string& csv) {
    const std::string ext = ".csv";
    if (csv.size() > ext.size() && csv.compare(csv.size() - ext.size(), ext.size(), ext) == 0)
        return csv.substr(0, csv.size() - ext.size()) + "_summary.csv";
    return csv + "_summary.csv";
}

bool open_for_write(const std::string& path, std::ofstream& f) {
    std::filesystem::path p(path);
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    f.open(path);
    return static_cast<bool>(f);
}

}  // namespace

int run_benchmark(const Options& opt, const std::vector<FileInfo>& files, const TaskConfig& cfg) {
    if (files.empty()) {
        util::log_error("benchmark needs at least one .txt file in '" + opt.dir + "'");
        return 2;
    }

    const unsigned cores = std::thread::hardware_concurrency();
    const std::string task = to_string(cfg.type);
    const std::string part = to_string(opt.partition);

    std::printf("Benchmark: task=%s, %zu files (%s), repeats=%d, partition=%s, logical CPUs=%u\n",
                task.c_str(), files.size(), util::human_bytes(total_size(files)).c_str(),
                opt.repeats, part.c_str(), cores);
    std::printf("Each configuration runs once as a warm-up (not counted), then %d timed runs.\n\n",
                opt.repeats);
    std::fflush(stdout);

    std::vector<RawRow> raw;
    std::vector<SummaryRow> summary;
    bool all_correct = true;
    int checked_runs = 0;

    // ---- sequential baseline ----
    run_sequential(files, cfg);  // warm-up: loads the files into the OS cache
    if (util::g_interrupted) { util::log_error("interrupted"); return 2; }

    Result reference;
    std::vector<double> times;
    for (int r = 1; r <= opt.repeats; ++r) {
        reference = run_sequential(files, cfg);
        if (util::g_interrupted) { util::log_error("interrupted"); return 2; }
        times.push_back(reference.elapsed_ms);
        raw.push_back({"sequential", "-", 1, r, reference.elapsed_ms, true});
    }
    SummaryRow seq_row{"sequential", "-", 1, compute_stats(times), 1.0, 1.0, true};
    summary.push_back(seq_row);
    const double seq_mean = seq_row.stats.mean;

    // ---- parallel runs ----
    const Ipc methods[] = {Ipc::Pipe, Ipc::Shm};
    for (Ipc ipc : methods) {
        for (int p : opt.procs_list) {
            std::printf("Running ipc=%s procs=%d ...\n", to_string(ipc), p);
            std::fflush(stdout);
            auto groups = partition_files(files, p, opt.partition);

            auto run_once = [&](ParallelOutcome& po) {
                po = (ipc == Ipc::Pipe) ? run_pipe_engine(groups, cfg) : run_shm_engine(groups, cfg);
            };

            ParallelOutcome po;
            run_once(po);  // warm-up
            if (!po.ok) {
                util::log_error(po.error);
                return 2;
            }

            std::vector<double> t;
            bool correct = true;
            for (int r = 1; r <= opt.repeats; ++r) {
                run_once(po);
                if (!po.ok) {
                    util::log_error(po.error);
                    return 2;
                }
                const bool same = same_counts(po.merged, reference);
                correct = correct && same;
                ++checked_runs;
                t.push_back(po.total_ms);
                raw.push_back({to_string(ipc), part, p, r, po.total_ms, same});
            }
            all_correct = all_correct && correct;

            SummaryRow row;
            row.ipc = to_string(ipc);
            row.partition = part;
            row.procs = p;
            row.stats = compute_stats(t);
            row.speedup = row.stats.mean > 0 ? seq_mean / row.stats.mean : 0;
            row.efficiency = row.speedup / p;
            row.correct = correct;
            summary.push_back(row);
        }
    }

    // ---- results table ----
    std::printf("\n%-11s %5s %11s %9s %9s %9s %8s %10s %8s\n", "method", "procs", "mean (ms)",
                "stddev", "min", "max", "speedup", "efficiency", "correct");
    for (const SummaryRow& s : summary)
        std::printf("%-11s %5d %11.2f %9.2f %9.2f %9.2f %7.2fx %9.0f%% %8s\n", s.ipc.c_str(),
                    s.procs, s.stats.mean, s.stats.stddev, s.stats.min, s.stats.max, s.speedup,
                    s.efficiency * 100.0, s.correct ? "yes" : "NO");

    // ---- CSV files ----
    const std::string sum_path = summary_path(opt.csv);
    std::ofstream rawf, sumf;
    if (!open_for_write(opt.csv, rawf) || !open_for_write(sum_path, sumf)) {
        util::log_error("cannot write CSV files (" + opt.csv + ")");
        return 2;
    }
    rawf << "task,ipc,partition,procs,run,time_ms,correct,cores\n";
    char line[256];
    for (const RawRow& r : raw) {
        std::snprintf(line, sizeof line, "%s,%s,%s,%d,%d,%.3f,%d,%u\n", task.c_str(),
                      r.ipc.c_str(), r.partition.c_str(), r.procs, r.run, r.time_ms,
                      r.correct ? 1 : 0, cores);
        rawf << line;
    }
    sumf << "task,ipc,partition,procs,mean_ms,stddev_ms,min_ms,max_ms,speedup,efficiency,correct,cores\n";
    for (const SummaryRow& s : summary) {
        std::snprintf(line, sizeof line, "%s,%s,%s,%d,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%d,%u\n",
                      task.c_str(), s.ipc.c_str(), s.partition.c_str(), s.procs, s.stats.mean,
                      s.stats.stddev, s.stats.min, s.stats.max, s.speedup, s.efficiency,
                      s.correct ? 1 : 0, cores);
        sumf << line;
    }
    std::printf("\nRaw timings:     %s\nSummary:         %s\n", opt.csv.c_str(), sum_path.c_str());

    if (all_correct) {
        std::printf("Correctness:     PASS (all %d parallel runs matched the sequential result)\n",
                    checked_runs);
        return 0;
    }
    std::printf("Correctness:     FAIL (some parallel runs differed from the sequential result)\n");
    return 3;
}
