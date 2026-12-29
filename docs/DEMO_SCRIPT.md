# Demo script (5 to 7 minutes)

Open two terminals if you can: one to run commands, one to watch `ps` and `/dev/shm`. Do a full dry run before the presentation, and generate the dataset in advance because it takes a little while.

## Before you start

```
make clean && make
scripts/generate_dataset.sh data 2000 200 42
nproc
```

Say how many CPUs the machine has. It explains the results later.

## 1. The idea (30 seconds)

"One process uses one core. We split the files between several child processes created with `fork()`, they work at the same time, and the parent combines their results."

## 2. The data (30 seconds)

```
ls data | head
du -sh data
find data -name '*.txt' | wc -l
```

2000 text files, about 393 MB, spread over ten folders.

## 3. Sequential baseline (30 seconds)

```
./ppe --task wordcount --dir data --mode sequential
```

Point out the time. Optionally show that it matches the Linux tool:

```
find data -name '*.txt' | xargs cat | wc
```

## 4. Parallel with pipes (1 minute)

```
./ppe --task wordcount --dir data --procs 4 --ipc pipe --verify --verbose
```

Show the per-worker lines with their PIDs, the same totals as the sequential run, and the line `Verification: PASS`.

## 5. Parallel with shared memory (1 minute)

```
./ppe --task search --dir data --keyword error --procs 4 --ipc shm --verify --verbose
```

Point out the live progress line (it comes from the shared counter protected by the semaphore) and explain the layout: one slot per worker, and a semaphore around `files_done`.

## 6. Look at the processes (1 minute)

In the second terminal, while a run is going (slow it down on purpose):

```
PPE_TEST_DELAY_MS=20 ./ppe --task wordcount --dir data --procs 4 --ipc shm
```

```
ps -ef --forest | grep ppe
ls /dev/shm
```

Show one parent with four children and the `ppe_...` shared memory entry. When the run ends, check again: no processes, nothing in `/dev/shm`.

## 7. Ctrl+C and failures (45 seconds)

Start the slowed run again and press Ctrl+C. It prints "interrupted" and exits with code 2. Check `ps` and `/dev/shm` once more: clean.

Optional crash demo:

```
PPE_TEST_CRASH_WORKER=1 ./ppe --task wordcount --dir data --procs 4
```

The parent reports "worker 1 exited with code 7".

## 8. Benchmark and graphs (1.5 minutes)

```
./ppe --task wordcount --dir data --benchmark
python3 scripts/plot_results.py results/benchmark_summary.csv
```

Show the table and open `results/speedup_vs_processes.png`. Explain: speedup follows the number of cores and then flattens, pipes and shared memory are almost equal, and every run was checked against the sequential result.

## 9. Tests and teamwork (45 seconds)

```
make test
git log --oneline --graph | head -30
```

Show 55 passing checks and the phase-by-phase history with both authors.

## Likely questions

See `docs/VIVA_QA.md`.
