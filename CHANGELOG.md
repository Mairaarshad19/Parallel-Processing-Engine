# Changelog

## 1.0.0

First complete version.

- Word count and keyword search tasks over many `.txt` files
- Sequential baseline and a `--verify` option that compares it with the parallel result
- Parallel engine with `fork()` and pipes
- Parallel engine with POSIX shared memory and a process-shared semaphore
- Count-based and size-balanced partitioning
- Clean handling of crashed workers, unreadable files and Ctrl+C, with no zombies and no leftover shared memory
- Benchmark mode with warm-up, repeated runs, mean, standard deviation, speedup, efficiency and CSV output
- Graph script and real benchmark results from a 2 CPU machine
- Test script with 55 checks, sanitizer build, and GitHub Actions workflow
- README, architecture notes, report outline, viva questions and demo script

## Earlier milestones

- 0.4.0: benchmark module
- 0.3.0: shared memory engine
- 0.2.0: pipe engine
- 0.1.0: scanner, tasks and sequential baseline
