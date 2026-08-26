/*
 * ipc_demo.c
 *
 * Demonstrates process creation and inter-process communication using
 * direct system calls: fork(), pipe(), read()/write(), and wait().
 *
 * A parent process creates a child via fork(). They communicate through
 * an unnamed pipe: the child (producer) computes a batch of values and
 * writes them to the pipe; the parent (consumer) reads them and reduces
 * them. We measure end-to-end wall-clock time with clock_gettime() to
 * see the real cost of process creation + IPC for a given workload size,
 * comparing it against doing the same work in a single process (no fork).
 *
 * Build: gcc -Wall ipc_demo.c -o ipc_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <time.h>
#include <string.h>

#define BATCH_SIZE 200000

static double elapsed_ms(struct timespec start, struct timespec end) {
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1e6;
}

/* Does some CPU work and returns a checksum - stands in for "real" work
   a producer process might do (e.g. computing a batch of results). */
static long compute_batch(int start_val, int count) {
    long acc = 0;
    for (int i = 0; i < count; i++) {
        long v = (long)(start_val + i);
        acc += (v * v) % 97; /* widen to long before multiplying: avoids
                                 signed 32-bit overflow (UB) once v exceeds
                                 ~46,340 and v*v exceeds INT_MAX */
    }
    return acc;
}

static void run_with_fork_and_pipe(void) {
    int fd[2];
    if (pipe(fd) == -1) {
        perror("pipe");
        exit(1);
    }

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        exit(1);
    }

    if (pid == 0) {
        /* Child: producer. Close the read end, compute, write result, exit. */
        close(fd[0]);
        long result = compute_batch(0, BATCH_SIZE);
        ssize_t written = write(fd[1], &result, sizeof(result));
        if (written != sizeof(result)) {
            perror("write");
            close(fd[1]);
            _exit(1);
        }
        close(fd[1]);
        _exit(0);
    } else {
        /* Parent: consumer. Close the write end, read the child's result. */
        close(fd[1]);
        long child_result = 0;
        ssize_t n = read(fd[0], &child_result, sizeof(child_result));
        close(fd[0]);

        int status;
        waitpid(pid, &status, 0); /* reap the child, avoid a zombie process */

        clock_gettime(CLOCK_MONOTONIC, &t1);

        printf("[fork+pipe] read %zd bytes, child result=%ld, child exit status=%d\n",
               n, child_result, WEXITSTATUS(status));
        printf("[fork+pipe] elapsed: %.3f ms\n", elapsed_ms(t0, t1));
    }
}

static void run_single_process_baseline(void) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    long result = compute_batch(0, BATCH_SIZE);
    clock_gettime(CLOCK_MONOTONIC, &t1);

    printf("[no fork]   result=%ld\n", result);
    printf("[no fork]   elapsed: %.3f ms\n", elapsed_ms(t0, t1));
}

int main(void) {
    printf("Baseline: same work, single process, no IPC\n");
    run_single_process_baseline();

    printf("\nSame work split across parent/child via fork() + pipe()\n");
    run_with_fork_and_pipe();

    printf("\nNote: the fork+pipe version is typically slower here because the\n"
           "workload is small relative to the fixed cost of process creation and\n"
           "context switching - a real-world lesson in when IPC/multiprocessing\n"
           "actually pays off versus when it just adds overhead.\n");
    return 0;
}
