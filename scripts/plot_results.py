#!/usr/bin/env python3
"""Make the benchmark graphs from the summary CSV written by `ppe --benchmark`.

Usage:
    python3 scripts/plot_results.py [summary_csv] [--out DIR] [--prefix TEXT]

Example:
    ./ppe --task wordcount --dir data --benchmark
    python3 scripts/plot_results.py results/benchmark_summary.csv

Creates four PNG files in the output folder (default: results/):
    time_vs_processes.png       mean time with standard deviation bars
    speedup_vs_processes.png    measured speedup against the ideal line
    efficiency_vs_processes.png speedup divided by the number of processes
    pipe_vs_shm.png             pipes and shared memory side by side
Use --prefix to keep graphs of different runs apart (for example "search_").
"""
import argparse
import csv
import os
import sys

import matplotlib

matplotlib.use("Agg")  # draw to files, no window needed
import matplotlib.pyplot as plt  # noqa: E402

# Colors are slots 1 and 2 of a palette checked for color blind readers.
# Text colors stay neutral; only the marks carry the series color. The two
# series use different marker shapes and sizes, so they stay readable when the
# lines lie on top of each other (pipes and shared memory are often very close).
PIPE = "#257de0"
SHM = "#f47230"
SEQ = "#666666"
INK = "#191919"
INK_SOFT = "#666666"
GRID = "#e5e5e5"

STYLE = {"pipe": (PIPE, "o", "Pipes"), "shm": (SHM, "s", "Shared memory")}


def read_summary(path):
    rows = []
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            rows.append(
                {
                    "task": r["task"],
                    "ipc": r["ipc"],
                    "procs": int(r["procs"]),
                    "mean": float(r["mean_ms"]),
                    "std": float(r["stddev_ms"]),
                    "speedup": float(r["speedup"]),
                    "eff": float(r["efficiency"]),
                    "cores": int(r["cores"]),
                }
            )
    return rows


def prepare_axes(title, subtitle, ylabel, procs):
    fig, ax = plt.subplots(figsize=(8, 5))
    fig.patch.set_facecolor("white")
    ax.set_facecolor("white")
    ax.set_title(title, loc="left", fontsize=13, color=INK, pad=26, fontweight="bold")
    ax.text(0, 1.03, subtitle, transform=ax.transAxes, fontsize=9.5, color=INK_SOFT)
    ax.set_xlabel("Number of worker processes", color=INK_SOFT)
    ax.set_ylabel(ylabel, color=INK_SOFT)
    ax.set_xscale("log", base=2)
    ax.set_xticks(procs)
    ax.set_xticklabels([str(p) for p in procs])
    ax.minorticks_off()
    ax.grid(axis="y", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color("#bbbbbb")
    ax.tick_params(colors=INK_SOFT)
    return fig, ax


def finish(fig, ax, path, handles=True):
    if handles:
        # Legend below the plot so it never covers the lines or bars.
        ax.legend(frameon=False, loc="upper center", bbox_to_anchor=(0.5, -0.15), ncol=4,
                  labelcolor=INK)
    fig.tight_layout()
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    print("wrote", path)


def series(rows, ipc):
    return sorted((r for r in rows if r["ipc"] == ipc), key=lambda r: r["procs"])


def main():
    ap = argparse.ArgumentParser(description="Plot ppe benchmark results")
    ap.add_argument("summary", nargs="?", default="results/benchmark_summary.csv")
    ap.add_argument("--out", default="results")
    ap.add_argument("--prefix", default="")
    args = ap.parse_args()

    if not os.path.exists(args.summary):
        sys.exit(f"summary file not found: {args.summary} (run ppe --benchmark first)")
    rows = read_summary(args.summary)
    seq = [r for r in rows if r["ipc"] == "sequential"]
    if not seq or not any(r["ipc"] in STYLE for r in rows):
        sys.exit("the summary file has no sequential or parallel rows")
    os.makedirs(args.out, exist_ok=True)

    task = seq[0]["task"]
    cores = seq[0]["cores"]
    seq_mean = seq[0]["mean"]
    procs = sorted({r["procs"] for r in rows if r["ipc"] in STYLE})
    subtitle = f"{task} task, measured on a machine with {cores} logical CPUs"

    def out(name):
        return os.path.join(args.out, args.prefix + name)

    # 1. time vs processes -------------------------------------------------
    fig, ax = prepare_axes("Run time against number of processes", subtitle, "Time (ms)", procs)
    ax.axhline(seq_mean, color=SEQ, linestyle="--", linewidth=1.5, label=f"Sequential ({seq_mean:.0f} ms)")
    for ipc, (color, marker, label) in STYLE.items():
        s = series(rows, ipc)
        if not s:
            continue
        ax.errorbar([r["procs"] for r in s], [r["mean"] for r in s], yerr=[r["std"] for r in s],
                    color=color, marker=marker, markersize=(10 if ipc == "pipe" else 6), zorder=(3 if ipc == "shm" else 2),
                    linewidth=2, capsize=3,
                    markeredgecolor="white", markeredgewidth=1.5, label=label)
    ax.set_ylim(bottom=0)
    finish(fig, ax, out("time_vs_processes.png"))

    # 2. speedup -----------------------------------------------------------
    fig, ax = prepare_axes("Speedup against number of processes", subtitle,
                           "Speedup (sequential time / parallel time)", procs)
    ax.plot(procs, procs, color=SEQ, linestyle="--", linewidth=1.5, label="Ideal (linear)")
    for ipc, (color, marker, label) in STYLE.items():
        s = series(rows, ipc)
        if not s:
            continue
        ax.plot([r["procs"] for r in s], [r["speedup"] for r in s], color=color, marker=marker,
                markersize=(10 if ipc == "pipe" else 6), zorder=(3 if ipc == "shm" else 2),
                linewidth=2, markeredgecolor="white", markeredgewidth=1.5, label=label)
    if cores in procs or min(procs) <= cores <= max(procs):
        ax.axvline(cores, color=INK_SOFT, linestyle=":", linewidth=1.2)
        ax.text(cores, ax.get_ylim()[1] * 0.97, f" {cores} CPUs", color=INK_SOFT, fontsize=9, va="top")
    ax.set_ylim(bottom=0)
    finish(fig, ax, out("speedup_vs_processes.png"))

    # 3. efficiency --------------------------------------------------------
    fig, ax = prepare_axes("Efficiency against number of processes", subtitle,
                           "Efficiency (speedup / processes, %)", procs)
    for ipc, (color, marker, label) in STYLE.items():
        s = series(rows, ipc)
        if not s:
            continue
        ax.plot([r["procs"] for r in s], [r["eff"] * 100 for r in s], color=color, marker=marker,
                markersize=(10 if ipc == "pipe" else 6), zorder=(3 if ipc == "shm" else 2),
                linewidth=2, markeredgecolor="white", markeredgewidth=1.5, label=label)
    ax.axhline(100, color=SEQ, linestyle="--", linewidth=1.5, label="Perfect (100%)")
    ax.set_ylim(0, 115)
    finish(fig, ax, out("efficiency_vs_processes.png"))

    # 4. pipes vs shared memory -------------------------------------------
    fig, ax = prepare_axes("Pipes compared with shared memory", subtitle, "Mean time (ms)", procs)
    ax.set_xscale("linear")
    ax.set_xticks(range(len(procs)))
    ax.set_xticklabels([str(p) for p in procs])
    width = 0.36
    for k, (ipc, (color, _marker, label)) in enumerate(STYLE.items()):
        s = {r["procs"]: r for r in series(rows, ipc)}
        xs = [i + (k - 0.5) * (width + 0.03) for i in range(len(procs))]
        ys = [s[p]["mean"] if p in s else 0 for p in procs]
        es = [s[p]["std"] if p in s else 0 for p in procs]
        ax.bar(xs, ys, width=width, color=color, yerr=es, capsize=3, label=label,
               error_kw={"ecolor": INK_SOFT, "elinewidth": 1})
    ax.axhline(seq_mean, color=SEQ, linestyle="--", linewidth=1.5, label=f"Sequential ({seq_mean:.0f} ms)")
    ax.set_ylim(bottom=0)
    finish(fig, ax, out("pipe_vs_shm.png"))


if __name__ == "__main__":
    main()
