# Report outline

A ready structure for the university report. Sections marked **[fill in]** need your own words or your own numbers. Everything else can be adapted from this project.

## 1. Introduction

Operating systems let many programs run at the same time by creating processes. This project builds a small tool that uses several processes to finish one big job faster, and measures how much faster it really gets.

## 2. Problem statement

Counting words or searching a keyword across thousands of text files takes a long time in one process, because a single process uses only one CPU core at a time. Can the job be divided among several processes, and what does it cost to combine their results?

## 3. Objectives

1. Show how a parent creates child processes with `fork()`.
2. Show two ways to send results back: pipes and shared memory.
3. Show correct synchronization with a semaphore.
4. Measure the speedup for 1, 2, 4 and 8 processes with repeated runs.
5. Prove that the parallel result is always identical to the sequential one.

## 4. Background

Write a short paragraph for each of these (the lab manuals and `docs/VIVA_QA.md` have the material):

- Process, parent and child, `fork()`, `exec()`, `wait()` (Labs 5, 6)
- Zombie processes and why the parent must wait
- Inter-process communication: pipes (message passing) and shared memory (Lab 7)
- Race condition, critical section, semaphore
- Signals (`SIGINT`, `SIGTERM`)
- Speedup, efficiency and Amdahl's law

## 5. System design

Use the diagrams from `docs/ARCHITECTURE.md`:

- Overall flow (scan, partition, fork, work, collect, merge, verify)
- Pipe layout (one pipe per worker)
- Shared memory layout (header with semaphore, one result slot per worker)
- The two partitioning strategies

## 6. Implementation

- Language and tools: C++17, g++, make, POSIX system calls, Python and matplotlib for graphs, Git and GitHub for teamwork.
- Describe each source file in one or two sentences (the table in `README.md` helps).
- Point out the important details: closing unused pipe ends, reading before waiting, `_exit()` in children, `O_EXCL` for the shared memory name, cleanup in a destructor, signal handlers without `SA_RESTART`.
- Teamwork: phases, branches, pull requests and commit messages (show the git log).

## 7. Testing

- Known answers on a small dataset, checked with `wc` and `grep`.
- Parallel result compared with sequential result for 48 combinations of task, process count, communication method and partitioning.
- Edge cases: empty folder, one file, more workers than files, very long lines, missing folder, unreadable file.
- Failure handling: crashed worker, Ctrl+C during a run and during a benchmark.
- Cleanup: no zombie processes, no leftover shared memory.
- Sanitizer build with no errors.
- Result: 55 of 55 checks pass (`make test`).

## 8. Results and analysis

Test machine: **[fill in: CPU model, logical CPUs from `nproc`, RAM, OS]**. Our reference run used 2 logical CPUs, 2000 files, about 393 MB.

Word count, mean of 5 runs (size partitioning):

| Method | Processes | Mean time (ms) | Speedup |
|---|---|---|---|
| sequential | 1 | 2238 | 1.00x |
| pipes | 2 | 1174 | 1.91x |
| pipes | 4 | 1222 | 1.83x |
| pipes | 8 | 1144 | 1.96x |
| shared memory | 2 | 1172 | 1.91x |
| shared memory | 4 | 1134 | 1.97x |
| shared memory | 8 | 1126 | 1.99x |

**[fill in: your own run, ideally on a machine with more cores]**

Insert the four graphs from `results/`: time, speedup, efficiency and pipes versus shared memory.

Points to discuss:

- Speedup is close to the number of cores (about 1.9x with 2 CPUs) and then stays flat, because extra processes only share the same cores.
- Efficiency drops as more processes are added for the same reason.
- Pipes and shared memory perform about the same, and the small differences change from run to run, because each worker sends only a tiny result so communication is not the bottleneck.
- Very small inputs run slower in parallel, because starting processes costs more than the work.
- Variation between runs (standard deviation) comes from the operating system scheduler and disk cache.

## 9. Limitations

- Only `.txt` files, ASCII word rules.
- Results must be fixed-size numbers (no lists of words).
- Measurements depend on the machine, its core count and the disk cache.
- A worker killed from outside while holding the semaphore could block other workers.

## 10. Conclusion

The engine shows that dividing a job between processes gives a real speedup that is limited by the number of CPU cores, and that pipes and shared memory are both suitable for returning results. It also shows the care needed for correct process handling: closing unused descriptors, waiting for children, synchronizing shared data and cleaning up resources.

**[fill in: one or two sentences about what you learned]**

## 11. Future work

- Run on a machine with many cores and show the speedup curve continuing upward.
- Add a task that needs variable-size results, for example the most frequent words.
- Compare with a thread-based version.
- Let a worker call `exec()` to run a separate worker program.

## 12. References

- The Linux Command Line, William E. Shotts Jr.
- Course lab manuals 1 to 7 (Linux basics, processes, fork/exec/wait, IPC).
- Linux manual pages: `fork(2)`, `pipe(2)`, `waitpid(2)`, `shm_open(3)`, `mmap(2)`, `sem_init(3)`, `sigaction(2)`.
- **[fill in: any book or web pages you used]**
