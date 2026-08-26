/*
 * scheduler_sim.c
 *
 * Simulates a simple preemptive priority scheduler using real OS threads
 * (pthreads) as stand-ins for processes. Each "process" moves through the
 * classic states: NEW -> READY -> RUNNING -> (BLOCKED <-> READY) -> TERMINATED.
 *
 * A single "CPU" (mutex-protected critical section) is shared by all worker
 * threads, so only one process actually "runs" at a time - this models a
 * single-core scheduler even though multiple pthreads exist. A dispatcher
 * thread picks the next READY process by priority (like a priority queue
 * scheduler would), which demonstrates thread synchronization with mutexes
 * and condition variables rather than busy-waiting.
 *
 * Build: gcc -Wall -pthread scheduler.c -o scheduler_sim
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

#define NUM_PROCESSES 5
#define MAX_BURSTS 3

typedef enum { NEW, READY, RUNNING, BLOCKED, TERMINATED } proc_state_t;

static const char *state_name(proc_state_t s) {
    switch (s) {
        case NEW: return "NEW";
        case READY: return "READY";
        case RUNNING: return "RUNNING";
        case BLOCKED: return "BLOCKED";
        case TERMINATED: return "TERMINATED";
    }
    return "?";
}

typedef struct {
    int pid;
    int priority;         /* lower number = higher priority */
    int bursts_remaining; /* how many CPU bursts this "process" needs */
    proc_state_t state;
    long total_wait_ns;
    long total_run_ns;
} process_t;

static process_t table[NUM_PROCESSES];
static pthread_mutex_t cpu_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready_cond = PTHREAD_COND_INITIALIZER;
static int processes_remaining = NUM_PROCESSES;

static long ns_diff(struct timespec a, struct timespec b) {
    return (b.tv_sec - a.tv_sec) * 1000000000L + (b.tv_nsec - a.tv_nsec);
}

/* Picks the highest-priority READY process. Returns index or -1. */
static int pick_next_ready(void) {
    int best = -1;
    for (int i = 0; i < NUM_PROCESSES; i++) {
        if (table[i].state == READY) {
            if (best == -1 || table[i].priority < table[best].priority) {
                best = i;
            }
        }
    }
    return best;
}

/* Each "process" is really a pthread that repeatedly asks the scheduler
   for CPU time, does simulated work, and sometimes blocks (e.g. on I/O). */
void *process_worker(void *arg) {
    int idx = *(int *)arg;
    struct timespec ready_at, run_start;

    while (1) {
        pthread_mutex_lock(&table_lock);
        if (table[idx].bursts_remaining <= 0) {
            table[idx].state = TERMINATED;
            processes_remaining--;
            pthread_cond_broadcast(&ready_cond);
            pthread_mutex_unlock(&table_lock);
            break;
        }
        table[idx].state = READY;
        clock_gettime(CLOCK_MONOTONIC, &ready_at);
        pthread_cond_broadcast(&ready_cond);
        pthread_mutex_unlock(&table_lock);

        /* Wait until the dispatcher grants this process the CPU. */
        pthread_mutex_lock(&cpu_lock);
        pthread_mutex_lock(&table_lock);
        while (table[idx].state != RUNNING) {
            pthread_mutex_unlock(&table_lock);
            pthread_cond_wait(&ready_cond, &cpu_lock);
            pthread_mutex_lock(&table_lock);
        }
        clock_gettime(CLOCK_MONOTONIC, &run_start);
        table[idx].total_wait_ns += ns_diff(ready_at, run_start);
        pthread_mutex_unlock(&table_lock);

        /* --- simulated CPU burst --- */
        usleep(20000 + (rand() % 30000));
        /* --- end burst --- */

        struct timespec run_end;
        clock_gettime(CLOCK_MONOTONIC, &run_end);

        pthread_mutex_lock(&table_lock);
        table[idx].total_run_ns += ns_diff(run_start, run_end);
        table[idx].bursts_remaining--;
        table[idx].state = (rand() % 4 == 0) ? BLOCKED : READY;
        printf("  [pid %d] ran for a burst, %d burst(s) left, now %s\n",
               table[idx].pid, table[idx].bursts_remaining, state_name(table[idx].state));
        pthread_mutex_unlock(&table_lock);
        pthread_mutex_unlock(&cpu_lock);

        if (table[idx].state == BLOCKED) {
            usleep(15000); /* simulate I/O wait */
            pthread_mutex_lock(&table_lock);
            table[idx].state = READY;
            pthread_cond_broadcast(&ready_cond);
            pthread_mutex_unlock(&table_lock);
        }
    }
    return NULL;
}

/* Dispatcher thread: the actual "scheduler" - repeatedly selects the
   highest-priority READY process and lets it run. */
void *dispatcher(void *arg) {
    (void)arg;
    while (1) {
        pthread_mutex_lock(&table_lock);
        if (processes_remaining == 0) {
            pthread_mutex_unlock(&table_lock);
            break;
        }
        int idx = pick_next_ready();
        if (idx != -1) {
            table[idx].state = RUNNING;
            pthread_cond_broadcast(&ready_cond);
        }
        pthread_mutex_unlock(&table_lock);
        usleep(2000); /* dispatcher tick */
    }
    return NULL;
}

int main(void) {
    pthread_t threads[NUM_PROCESSES], dispatcher_thread;
    int ids[NUM_PROCESSES];

    srand((unsigned)time(NULL));
    printf("Starting scheduler simulation with %d processes...\n\n", NUM_PROCESSES);

    for (int i = 0; i < NUM_PROCESSES; i++) {
        table[i].pid = 1000 + i;
        table[i].priority = rand() % 5;
        table[i].bursts_remaining = 1 + (rand() % MAX_BURSTS);
        table[i].state = NEW;
        ids[i] = i;
        printf("  Created pid=%d priority=%d bursts=%d\n",
               table[i].pid, table[i].priority, table[i].bursts_remaining);
    }
    printf("\n");

    pthread_create(&dispatcher_thread, NULL, dispatcher, NULL);
    for (int i = 0; i < NUM_PROCESSES; i++) {
        pthread_create(&threads[i], NULL, process_worker, &ids[i]);
    }

    for (int i = 0; i < NUM_PROCESSES; i++) pthread_join(threads[i], NULL);
    pthread_join(dispatcher_thread, NULL);

    printf("\nAll processes terminated. Final stats:\n");
    printf("%-6s %-9s %-14s %-14s\n", "PID", "Priority", "Wait(ms)", "Run(ms)");
    for (int i = 0; i < NUM_PROCESSES; i++) {
        printf("%-6d %-9d %-14.2f %-14.2f\n",
               table[i].pid, table[i].priority,
               table[i].total_wait_ns / 1e6, table[i].total_run_ns / 1e6);
    }
    return 0;
}
