# Architecture

This document explains how the Parallel Processing Engine works inside, and which operating system ideas each part shows.

## 1. The flow of one parallel run

1. `main.cpp` parses the command line (`cli.cpp`).
2. `file_scanner.cpp` walks the folder and collects every `.txt` file with its size, sorted by path so every run sees the same order.
3. `partitioner.cpp` splits that list into one group per worker.
4. One of the two engines creates the communication channel and forks the children.
5. Each child runs the task (`tasks.cpp`) on its own group and hands one `Result` back to the parent.
6. The parent waits for every child, checks how each one ended, and merges the results.
7. If `--verify` is on, the same job runs once more in a single process and every counter is compared.

The time we report for a parallel run starts just before the first `fork()` and ends when the merged result is ready. Scanning the folder is timed separately and printed on its own line.

## 2. The Result struct

Every worker produces the same small struct of plain numbers:

```
files_processed, lines, words, chars,
matching_lines, total_matches, errors, elapsed_ms
```

It has no strings or pointers, so it can be copied byte for byte. That is why the exact same struct can travel through a pipe or sit in a shared memory slot. The parent merges results by adding the counters. For `elapsed_ms` it keeps the maximum, because workers run at the same time and the slowest one decides how long the whole job takes.

## 3. Partitioning

- **count**: files are dealt out like playing cards, so every worker gets the same number of files (give or take one).
- **size**: the biggest file goes first to the worker that currently has the least data, then the next biggest, and so on. This keeps the total bytes per worker close, so one worker does not end up with all the large files and finish long after the others. It is the default.

If there are fewer files than requested workers, only as many workers as files are started.

## 4. Pipe engine

```
                  +--> child 0 --writes Result--> pipe 0 --+
   parent --fork--+--> child 1 --writes Result--> pipe 1 --+--> parent reads all, merges
                  +--> child 2 --writes Result--> pipe 2 --+
```

- All pipes are created before the first `fork()`, so both sides have them.
- A child closes the read end of every pipe and the write end of every pipe except its own. If it kept the other write ends open, the parent would never see end-of-file on those pipes while some other child still held them.
- The parent closes the write end of each pipe right after forking, since it never writes.
- The parent reads the results first and waits for the children afterwards. A child that fills a pipe blocks until somebody reads it, so waiting first could deadlock. Our results are tiny, but this is the safe order.
- `read()` and `write()` can transfer less than asked, so both are wrapped in loops.
- Children leave with `_exit()`, not `exit()`, so they do not flush stdio buffers that were copied from the parent (which would print things twice).
- After reading, the parent calls `waitpid()` for every child, so no zombie processes remain, and checks the exit status. A worker that exited with an error or sent an incomplete result makes the whole run fail with a clear message.

## 5. Shared memory engine

```
+----------------------------+--------+--------+-----+----------+
| header: semaphore,         | slot 0 | slot 1 | ... | slot n-1 |
|  files_done, workers_done  | Result | Result |     | Result   |
+----------------------------+--------+--------+-----+----------+
```

- The parent creates the region with `shm_open`, sets its size with `ftruncate` and maps it with `mmap(MAP_SHARED)`. The children inherit the mapping through `fork()`.
- Each worker writes its final `Result` only into its own slot, so results need no locking.
- `files_done` is different: every worker adds to it after each file. That is a classic critical section, so it is protected by a semaphore created with `sem_init(&lock, 1, 1)`. The middle argument `1` means the semaphore is shared between processes, and the starting value `1` makes it behave like a lock.
- With `--verbose` the parent polls with `waitpid(WNOHANG)` and prints a live progress line from `files_done`. It reads the counter without taking the semaphore, so a killed worker can never block the parent.
- The region is owned by a small class whose destructor always runs `sem_destroy`, `munmap` and `shm_unlink`. That is how the region is removed even when the run fails or is interrupted.
- The region name contains the parent's PID, and creation uses `O_EXCL`, so a leftover region from another run is never silently reused.

## 6. Signals and cleanup

- The parent installs handlers for `SIGINT` and `SIGTERM` that only set a flag. They are installed without `SA_RESTART`, so a blocking `read()` or `waitpid()` returns early (`EINTR`) and the parent can look at the flag.
- When the flag is set, the parent sends `SIGTERM` to all children, waits for them, cleans up, and exits with code 2 and the message "interrupted".
- Children reset the handlers to the default after `fork()`, so they simply die when told to stop.
- The benchmark checks the flag between runs, so Ctrl+C also works there.

## 7. Two test hooks

These exist only so the test script can create failures on purpose, and they do nothing unless the environment variable is set:

- `PPE_TEST_CRASH_WORKER=<n>`: worker `n` exits immediately with code 7 and sends nothing. Used to check that the parent reports a failed worker.
- `PPE_TEST_DELAY_MS=<ms>`: every file takes that many extra milliseconds, which gives the test time to send Ctrl+C in the middle of a run.

## 8. OS concepts used, and where

| Concept | Where |
|---|---|
| Process creation, parent and child | `fork()` in both engines |
| Waiting and exit status, zombies | `waitpid()`, `engine_common.cpp` |
| Inter-process communication, message passing | pipes, `pipe_engine.cpp` |
| Inter-process communication, shared memory | `shm_open`, `mmap`, `shm_engine.cpp` |
| Synchronization, critical section | semaphore around `files_done` |
| Signals | SIGINT and SIGTERM handling, SIGTERM to children |
| File system access | `std::filesystem` scan, `fopen`, `ifstream` |
| Load balancing | size-based partitioning |
| Performance measurement | `steady_clock`, repeated runs, speedup and efficiency |

## 9. Why the speedup stops

The ideal speedup with N processes is N, but it is limited by several things:

- The number of CPU cores. Processes beyond the core count just take turns.
- The cost of creating processes and collecting results, which is paid even when the work is small.
- Uneven work. If one worker gets more data it finishes last (Amdahl's law: the part that is not parallel, or not balanced, caps the gain).
- Shared resources such as the disk and memory bandwidth.

Our results show exactly this: close to 2x speedup on a machine with 2 CPUs, and no further gain with 4 or 8 workers.
