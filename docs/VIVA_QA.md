# Viva questions and answers

Short answers you can explain in your own words. Each one points to where it happens in our project.

## Processes

**1. What does `fork()` do and what does it return?**
It creates a new process that is a copy of the calling process. It returns 0 in the child, the child's PID in the parent, and -1 if it fails. Our engines use that return value to decide whether the code that follows runs as the child or the parent.

**2. What is the difference between `fork()` and `exec()`?**
`fork()` creates a new process, `exec()` replaces the program running inside a process with a different program. Shells use both together. In this project the children keep running our own code after `fork()`, so we do not need `exec()`.

**3. What is copy-on-write?**
After `fork()` the parent and child share the same memory pages until one of them writes. Only then does the kernel copy that page. This makes `fork()` cheap even for a big process.

**4. What is a zombie process and how do we avoid it?**
A child that has finished but whose exit status nobody has collected yet. It stays in the process table. We call `waitpid()` for every child, so none is left behind. The tests check with `ps` that there are no zombies after any run.

**5. What happens if the parent does not wait?**
Finished children stay as zombies until the parent exits. If the parent exits first, the children are adopted by `init` (PID 1), which cleans them up.

**6. Why does the child call `_exit()` and not `exit()`?**
`exit()` runs exit handlers and flushes stdio buffers. A forked child inherits a copy of the parent's buffers, so `exit()` could print the same output twice or run cleanup that belongs to the parent. `_exit()` skips all of that.

**7. How does the parent know a worker failed?**
It checks the status from `waitpid()` with `WIFEXITED` and `WEXITSTATUS` (or `WIFSIGNALED`). A non-zero exit code or a kill by a signal makes the run fail with a message such as "worker 1 exited with code 7". The tests create this situation on purpose.

**8. What is the difference between a process and a thread?**
Processes have separate address spaces, threads of one process share memory. Processes are better isolated, threads are cheaper to create and communicate faster. We use processes because the course lab is about process creation and IPC.

## Pipes and shared memory

**9. What is a pipe?**
A one-way byte channel in the kernel with a read end and a write end. Data written at one end is read at the other, in order. It is a form of message passing.

**10. Why do we close unused pipe ends?**
Two reasons. A reader only sees end-of-file when every write end is closed, so a forgotten write end can make the parent wait forever. And each open descriptor uses a resource. Every child closes the pipes that are not its own, and the parent closes the write ends right after forking.

**11. Why does the parent read from the pipes before calling `waitpid()`?**
A pipe has a limited buffer (64 KB on Linux by default). A child that fills it blocks until somebody reads. If the parent waited first, the two could block each other. Our result is tiny so it would not happen here, but reading first is the safe habit.

**12. What is shared memory and how did we create it?**
A memory region mapped into several processes, so they all see the same bytes. We use `shm_open` to create a named region, `ftruncate` to set its size and `mmap` with `MAP_SHARED` to map it. Children inherit the mapping through `fork()`.

**13. Pipes or shared memory, which is faster?**
Shared memory avoids copying data through the kernel, so it is usually faster for large data. In our project each worker sends only 64 bytes, so the difference is too small to measure, and the benchmark shows both are about equal.

**14. How do we make sure shared memory is removed?**
`shm_unlink` removes the name. We call it in a destructor, so it happens on success, on errors and on Ctrl+C. The test script checks that `/dev/shm` has no `ppe_` entries afterwards.

## Synchronization

**15. What is a race condition?**
A bug where the result depends on the timing of processes or threads that access shared data. For example, two workers both read `files_done` as 10 and both write 11, so one update is lost.

**16. What is a critical section?**
The part of the code that touches shared data and must not run in two processes at once. In our case it is the `files_done++` update.

**17. What is a semaphore and how did we use it?**
A counter with two atomic operations: `sem_wait` (wait until positive, then decrease) and `sem_post` (increase). Starting at 1, it works like a lock. We created it with `sem_init(&lock, 1, 1)`, where the first `1` means it is shared between processes, and wrapped every update of `files_done` in `sem_wait` and `sem_post`.

**18. Why do the workers' result slots not need a semaphore?**
Each worker writes only to its own slot, and the parent reads the slots only after all children have finished. Nobody reads and writes the same slot at the same time.

**19. What is a deadlock, and could it happen here?**
Processes waiting for each other forever. One example would be a worker killed while holding the semaphore, so other workers wait on it. That is a known limitation we mention in the README. The parent never takes the semaphore, so it can still stop everything.

## Signals

**20. What happens when you press Ctrl+C?**
The parent gets `SIGINT`. Our handler only sets a flag. Because it is installed without `SA_RESTART`, a blocking `read()` or `waitpid()` returns with `EINTR`, the parent sees the flag, sends `SIGTERM` to all children, waits for them, removes the shared memory and exits with code 2.

**21. Why does the handler only set a flag?**
Only a few functions are safe to call inside a signal handler. Setting a `volatile sig_atomic_t` is safe, so the real cleanup is done later in normal code.

## Performance

**22. What are speedup and efficiency?**
Speedup is the sequential time divided by the parallel time. Efficiency is speedup divided by the number of processes. Ideal values are N and 100%.

**23. Why did we not get 8 times faster with 8 processes?**
Our test machine has 2 CPUs, so at most two workers can run at the same moment. Beyond that, extra processes only take turns. Even with many cores, process start-up, uneven work, disk and memory limits keep the speedup below the ideal.

**24. What is Amdahl's law?**
The speedup of a program is limited by the part that cannot be done in parallel. If a fraction `s` is serial, the best possible speedup is `1 / s` no matter how many processors you add. Our scanning, forking and merging are the serial part.

**25. Why does a tiny input run slower in parallel?**
Creating processes and collecting results costs time, and that cost is larger than the work itself when the work is small. The sample output in the README shows 0.56 ms parallel against 0.02 ms sequential.

**26. Why do we run a warm-up and several repeats in the benchmark?**
The first read of a file comes from disk, later reads come from the OS cache, so the first run would look unfairly slow. A warm-up run fills the cache. Repeating the runs and taking the mean and standard deviation reduces the effect of random noise.

**27. Why do we partition by size?**
If one worker gets the biggest files it finishes last and the others sit idle, which wastes the parallelism. Giving the biggest file to the least loaded worker keeps the work balanced.

## Project

**28. How do you know the parallel result is correct?**
Every parallel run can be compared with the sequential run counter by counter (`--verify`). The benchmark does this for all its runs, and the test script compares 48 combinations. The word count was also checked against the Linux `wc` command and the search against `grep`.

**29. What would you improve with more time?**
Run on a many-core machine, support results of variable size such as the most frequent words, and compare with a thread-based version.

**30. How did you work as a team?**
We split the work into phases with an owner each, used one branch per phase, reviewed each other's pull requests and wrote commit messages in a fixed format. The git history shows this.
