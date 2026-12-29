# Parallel Processing Engine

A Linux program written in C++ that splits a big job across several child processes and measures how much faster it gets compared to doing the same job in one process.

The job is simple on purpose: count the lines, words and characters of many text files, or search them for a keyword. That keeps the focus on the operating system side of the project: creating processes with `fork()`, sending results back with pipes or POSIX shared memory, protecting shared data with a semaphore, and cleaning up properly afterwards.

This is an Operating Systems lab project by Maira Arshad and Minahil Mehmood (UET Lahore).

## What it does

The parent process scans a folder for `.txt` files and divides them into groups, one group per worker. It then forks one child process per group. Every child runs the task on its own files at the same time and sends a small result back to the parent. The parent adds the partial results together and prints the final answer.

Workers can send their results back in two ways, and you can choose with `--ipc`:

- `pipe`: each worker writes its result into its own pipe.
- `shm`: each worker writes into its own slot in a POSIX shared memory region. A process-shared semaphore protects a shared progress counter that all workers update.

The program can also run the same job in one process (`--mode sequential`) and compare the two results, so you always know the parallel answer is correct.

## Requirements

- Linux (tested on Ubuntu 24.04). `fork()` does not exist on plain Windows, so use a Linux VM or WSL2.
- `g++` with C++17 support and `make` (`sudo apt install build-essential`)
- Python 3 with `matplotlib`, only if you want to draw the graphs (`sudo apt install python3-matplotlib`)

## Build

```
make          # release build, creates ./ppe
make debug    # build with address and undefined behaviour sanitizers, creates ./ppe_debug
make clean
```

## Run

Create some test data first. This makes 2000 files of about 200 KB each (around 400 MB) in a folder called `data`:

```
scripts/generate_dataset.sh data 2000 200 42
```

For a quick try, a smaller set is enough: `scripts/generate_dataset.sh data 200 100`.

Then run a task:

```
./ppe --task wordcount --dir data --procs 4 --ipc pipe
./ppe --task search --dir data --keyword error --procs 8 --ipc shm --verbose
./ppe --task wordcount --dir data --procs 4 --verify
```

Sample output on the tiny test folder:

```
Task:            wordcount
Directory:       tests/data_small (4 files, 183 B)
Mode:            parallel (ipc=pipe, partition=size)
Workers:         3
------------------------------------------
Files processed: 4
Lines:           9
Words:           35
Characters:      183
Read errors:     0
------------------------------------------
Parallel time:   0.56 ms (scan time: 0.07 ms)
Sequential time: 0.02 ms
Speedup:         0.03x
Verification:    PASS (parallel result equals sequential result)
```

On a tiny input the parallel run is slower, which is normal: starting processes costs more than the work itself. The benefit shows up on large inputs, see the results below.

### Options

| Option | Meaning |
|---|---|
| `--task wordcount\|search` | what to do (required) |
| `--dir <path>` | folder to scan for `.txt` files, including subfolders (required) |
| `--keyword <text>` | keyword for the search task |
| `--ignore-case` | case-insensitive search |
| `--procs <N>` | number of worker processes, 1 to 64 (default 4) |
| `--ipc pipe\|shm` | how workers send results back (default `pipe`) |
| `--partition count\|size` | split files by equal count, or balance by file size (default `size`) |
| `--mode sequential\|parallel` | default `parallel` |
| `--verify` | also run sequentially and compare, exit code 3 on a mismatch |
| `--benchmark` | run the full benchmark instead of a single run |
| `--procs-list 1,2,4,8` | process counts for the benchmark |
| `--repeats <N>` | timed runs per configuration in the benchmark (default 5) |
| `--csv <path>` | raw benchmark CSV, the summary is written next to it as `_summary.csv` |
| `--verbose` | show per-worker details, and a live progress line in `shm` mode |

Exit codes: 0 success, 1 bad arguments, 2 runtime error (including Ctrl+C), 3 verification failed.

## Benchmark and results

```
./ppe --task wordcount --dir data --benchmark
python3 scripts/plot_results.py results/benchmark_summary.csv
```

The benchmark does one warm-up run per setting (not counted), then five timed runs, and reports the mean and standard deviation. It also checks every parallel result against the sequential one. Speedup is the sequential time divided by the parallel time, and efficiency is speedup divided by the number of processes.

These results are from our runs on a machine with **2 logical CPUs**, using 2000 files (about 393 MB), word count task, size-balanced partitioning:

| Method | Processes | Mean time (ms) | Speedup |
|---|---|---|---|
| sequential | 1 | 2238 | 1.00x |
| pipes | 2 | 1174 | 1.91x |
| pipes | 4 | 1222 | 1.83x |
| pipes | 8 | 1144 | 1.96x |
| shared memory | 2 | 1172 | 1.91x |
| shared memory | 4 | 1134 | 1.97x |
| shared memory | 8 | 1126 | 1.99x |

The most important thing in these numbers is the flat line after 2 processes. The machine only has two CPUs, so two workers already use all the processing power and extra workers cannot make it faster. With more cores the curve should keep rising, so run the benchmark on the best machine you have and mention its core count (`nproc`) in your report. Pipes and shared memory perform about the same here, and which one is slightly ahead changes between process counts and tasks, which is within the normal variation between runs. That fits the design: each worker sends only a tiny result, so communication is not the bottleneck. The search task shows the same pattern, and its graphs are in `results/` with the prefix `search_`.

The graphs (`time_vs_processes.png`, `speedup_vs_processes.png`, `efficiency_vs_processes.png`, `pipe_vs_shm.png`) and the raw CSV files are in the `results` folder.

## Tests

```
make test
```

This runs `scripts/run_tests.sh`, which checks known answers (verified with `wc` and `grep`), compares parallel and sequential results across many settings, tries edge cases (empty folder, more workers than files, very long lines, unreadable files), checks bad arguments, simulates a crashed worker and Ctrl+C, confirms that no shared memory or zombie processes are left behind, and runs the sanitizer build. The same script runs on every push through GitHub Actions.

## How it is organised

```
src/
  main.cpp               program flow
  cli.cpp                command line parsing
  file_scanner.cpp       finds the .txt files
  partitioner.cpp        splits files between workers
  tasks.cpp              wordcount and search for one file
  sequential_runner.cpp  the single process baseline
  pipe_engine.cpp        fork + pipes
  shm_engine.cpp         fork + shared memory + semaphore
  engine_common.cpp      helpers shared by both engines
  benchmark.cpp          repeated timing, statistics, CSV output
  result.cpp, util.cpp   result struct, timer, logging, signals
scripts/                 dataset generator, plotting, tests
tests/data_small/        tiny dataset with known answers
docs/                    architecture notes, report outline, viva questions, demo script
results/                 benchmark CSV files and graphs
```

More detail is in `docs/ARCHITECTURE.md`.

## Things to know

- Only files ending in `.txt` are read. Word counting follows the plain ASCII rules of `wc` (it matches `wc -l -w -c` on the test data), and search matches are counted without overlapping, like `grep -o`.
- Workers send fixed-size numeric results, so the program cannot return things like a list of the most common words. That would need variable-size messages.
- If a worker is killed from outside while it holds the semaphore in `shm` mode, the other workers could wait forever for it. The parent never takes the semaphore itself, so it can still stop everything and clean up.
- The timing compares one machine and one dataset. Disk caching matters: the benchmark runs each setting once before measuring so the files are already in memory.

## Team

Maira Arshad and Minahil Mehmood. The work was split into phases and reviewed through pull requests, you can see this in the git history.

## License

MIT, see `LICENSE`.
