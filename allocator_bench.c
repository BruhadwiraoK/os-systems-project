/*
 * allocator_bench.c
 *
 * Exercises the custom allocator (allocator.c) with a workload of mixed
 * allocation/free sizes, verifies correctness (writes + reads back known
 * patterns), prints internal stats (fragmentation, split/coalesce counts),
 * and times it against the standard library malloc/free for the same
 * workload so the overhead of a naive first-fit allocator is visible.
 *
 * Build: gcc -Wall allocator.c allocator_bench.c -o allocator_bench
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "allocator.h"

#define POOL_SIZE (1 * 1024 * 1024) /* 1 MB pool */
#define NUM_ALLOCS 2000

static double elapsed_ms(struct timespec a, struct timespec b) {
    return (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_nsec - a.tv_nsec) / 1e6;
}

/* Runs a mixed workload against the custom allocator and verifies that
   data written into each block survives untouched (catches overlapping
   blocks / bad pointer math bugs immediately). */
static void bench_custom_allocator(void) {
    if (allocator_init(POOL_SIZE) != 0) {
        fprintf(stderr, "allocator_init failed\n");
        return;
    }

    void *ptrs[NUM_ALLOCS] = {0};
    size_t sizes[NUM_ALLOCS];
    srand(42); /* fixed seed: reproducible workload */

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    int successful_allocs = 0;
    for (int i = 0; i < NUM_ALLOCS; i++) {
        sizes[i] = 16 + (rand() % 256);
        ptrs[i] = my_malloc(sizes[i]);
        if (ptrs[i]) {
            memset(ptrs[i], (i % 256), sizes[i]); /* stamp a known pattern */
            successful_allocs++;
        }

        /* Randomly free ~30% of earlier blocks to create fragmentation,
           which is exactly what exercises the splitting/coalescing logic. */
        if (i > 10 && (rand() % 3 == 0)) {
            int victim = rand() % i;
            if (ptrs[victim]) {
                my_free(ptrs[victim]);
                ptrs[victim] = NULL;
            }
        }
    }

    /* Verify every still-allocated block still holds its stamped pattern. */
    int corruption_found = 0;
    for (int i = 0; i < NUM_ALLOCS; i++) {
        if (!ptrs[i]) continue;
        unsigned char *p = (unsigned char *)ptrs[i];
        for (size_t j = 0; j < sizes[i]; j++) {
            if (p[j] != (unsigned char)(i % 256)) {
                corruption_found = 1;
                break;
            }
        }
    }

    for (int i = 0; i < NUM_ALLOCS; i++) {
        if (ptrs[i]) my_free(ptrs[i]);
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);

    allocator_stats_t stats;
    allocator_get_stats(&stats);

    printf("=== Custom allocator ===\n");
    printf("Successful allocations : %d / %d\n", successful_allocs, NUM_ALLOCS);
    printf("Data integrity check   : %s\n", corruption_found ? "FAILED (corruption!)" : "PASSED");
    printf("Total alloc() calls    : %zu\n", stats.alloc_count);
    printf("Total free() calls     : %zu\n", stats.free_count);
    printf("Block splits           : %zu\n", stats.split_count);
    printf("Block coalesces        : %zu\n", stats.coalesce_count);
    printf("Elapsed                : %.3f ms\n\n", elapsed_ms(t0, t1));

    allocator_destroy();
}

/* Same workload shape, using the standard library allocator, for comparison. */
static void bench_libc_malloc(void) {
    void *ptrs[NUM_ALLOCS] = {0};
    size_t sizes[NUM_ALLOCS];
    srand(42);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    for (int i = 0; i < NUM_ALLOCS; i++) {
        sizes[i] = 16 + (rand() % 256);
        ptrs[i] = malloc(sizes[i]);
        if (ptrs[i]) memset(ptrs[i], (i % 256), sizes[i]);

        if (i > 10 && (rand() % 3 == 0)) {
            int victim = rand() % i;
            if (ptrs[victim]) {
                free(ptrs[victim]);
                ptrs[victim] = NULL;
            }
        }
    }
    for (int i = 0; i < NUM_ALLOCS; i++) {
        if (ptrs[i]) free(ptrs[i]);
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("=== libc malloc/free (same workload) ===\n");
    printf("Elapsed                : %.3f ms\n", elapsed_ms(t0, t1));
}

int main(void) {
    bench_custom_allocator();
    bench_libc_malloc();
    printf("\nNote: the custom first-fit allocator is expected to be slower than\n"
           "glibc's malloc, which uses size-class bins and other optimizations\n"
           "this project intentionally omits for clarity.\n");
    return 0;
}
