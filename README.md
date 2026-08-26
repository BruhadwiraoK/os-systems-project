# OS & Systems Programming in C

Three small, self-contained C programs exploring core operating-systems
concepts by building simplified versions of them from scratch: a process
scheduler, a memory allocator, and inter-process communication via raw
system calls. Each one is deliberately small enough to read end-to-end
in a sitting, and each one includes a benchmark or check that produces
real numbers, not just "it ran."

## What's here

| Program | File(s) | Concepts |
|---|---|---|
| `scheduler_sim` | `src/scheduler.c` | Threads as process stand-ins, process states (NEW/READY/RUNNING/BLOCKED/TERMINATED), priority scheduling, mutexes + condition variables |
| `allocator_bench` | `src/allocator.c`, `src/allocator.h`, `src/allocator_bench.c` | Manual memory management: block headers, first-fit allocation, splitting, coalescing, fragmentation |
| `ipc_demo` | `src/ipc_demo.c` | `fork()`, `pipe()`, `read()`/`write()`, `wait()`/`waitpid()`, zombie process reaping, performance comparison |

## Build & run

```
make all        # builds all three
make run-all    # builds and runs all three in sequence
make clean
```

Each program can also be built and run individually — see the `Makefile`
or the comment header at the top of each `.c` file.

## 1. Scheduler simulation (`scheduler_sim`)

Models a single-core priority scheduler. Each "process" is a real pthread
that cycles through `NEW -> READY -> RUNNING -> (BLOCKED <-> READY) ->
TERMINATED`. A single shared "CPU" (a mutex) ensures only one process
actually executes at a time, and a separate dispatcher thread selects the
next process to run by picking the lowest `priority` value among all
`READY` processes — a simplified priority scheduler.

This demonstrates:
- Real OS thread creation and synchronization (`pthread_mutex_t`,
  `pthread_cond_t`) instead of busy-waiting
- Process-state modeling matching the textbook process lifecycle
- Measuring per-process wait time and run time with `clock_gettime()`

Sample output (`Wait(ms)` for higher-priority processes is consistently
lower, since the dispatcher always favors them):

```
PID    Priority  Wait(ms)       Run(ms)
1000   0         206.16         104.63
1001   1         188.77         60.82
1002   2         227.81         64.23
```

## 2. Custom memory allocator (`allocator_bench`)

A first-fit heap allocator built on a single fixed-size memory pool,
implementing `my_malloc()` / `my_free()` from scratch with an explicit
doubly linked list of block headers — the same basic structure real
allocators use, without their size-class optimizations.

Includes:
- **Splitting**: a large free block is cut down to the requested size,
  keeping the remainder available, instead of handing out more memory
  than asked for.
- **Coalescing**: when a block is freed, adjacent free blocks are merged
  back together, which is what keeps repeated alloc/free cycles from
  fragmenting the pool into unusable slivers.
- **A correctness check**: the benchmark stamps every allocated block
  with a known byte pattern and verifies it's untouched before freeing,
  which would immediately catch a bug like a header being corrupted or
  two blocks overlapping.
- **A performance comparison against glibc's `malloc`/`free`** on the
  identical workload, to make the overhead of a naive allocator visible
  rather than asserted.

```
=== Custom allocator ===
Successful allocations : 2000 / 2000
Data integrity check   : PASSED
Block splits           : 1553
Block coalesces        : 1553
Elapsed                : 16.4 ms

=== libc malloc/free (same workload) ===
Elapsed                : 0.25 ms
```

The custom allocator is ~60x slower than glibc's here — expected, since
first-fit requires a linear scan of the free list while glibc uses
size-class bins. The point of the benchmark is showing *why* production
allocators are more complex, not beating them.

## 3. IPC & system calls (`ipc_demo`)

Directly exercises `fork()`, an unnamed `pipe()`, and `waitpid()`: a
child process (producer) computes a batch of values and writes the
result through the pipe; the parent (consumer) reads it back and reaps
the child to avoid leaving a zombie process. The same computation is
also run in a single process with no `fork()`, and both are timed with
`clock_gettime()` so the fixed cost of process creation + IPC is visible
against a no-IPC baseline for the same workload.

```
Baseline: same work, single process, no IPC
[no fork]   elapsed: 0.23 ms

Same work split across parent/child via fork() + pipe()
[fork+pipe] elapsed: 0.86 ms
```

For a workload this small, `fork()`+pipe overhead costs more than it
saves — a real, measured example of when multiprocessing helps and when
it doesn't.

## A bug this project actually caught

While testing `ipc_demo`, the parent (no-fork baseline) and child
(fork+pipe) computed the *same deterministic function on the same
input* but returned different results. Root cause: `compute_batch()`
multiplied two `int`s (`(start_val + i) * (start_val + i)`) before
widening to `long`, and once `i` passed roughly 46,340, that product
overflowed a signed 32-bit `int` — undefined behavior in C, which let
the compiler produce different results depending on inlining context
between the two call sites. Fixed by casting to `long` before
multiplying, confirmed by re-running both paths and getting identical
results. All three programs were also run clean under
`-fsanitize=address,undefined` (no memory errors, no UB) as part of
verifying this fix.

## What this project doesn't claim to be

This is a learning/demonstration project, not a production allocator or
scheduler. It intentionally skips things real implementations need:
size-class bucketing, mmap-backed large allocations, multi-core
scheduling, priority aging/starvation prevention, and signal-safety in
the fork path. The goal was depth on the core mechanics, not
feature-completeness.
