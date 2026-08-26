#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

/*
 * A simple first-fit heap allocator built on top of a single sbrk()-style
 * memory pool. This exists to demonstrate the mechanics that malloc/free
 * hide from you: block headers, free-list traversal, splitting, and
 * coalescing of adjacent free blocks to fight fragmentation.
 */

typedef struct block_header {
    size_t size;              /* size of the usable memory (excludes header) */
    int free;                 /* 1 if this block is free, 0 if allocated */
    struct block_header *next;
    struct block_header *prev;
} block_header_t;

typedef struct {
    size_t total_pool_size;
    size_t bytes_allocated;   /* currently allocated (in-use) bytes */
    size_t bytes_free;        /* currently free bytes within the pool */
    size_t alloc_count;       /* total number of my_malloc calls */
    size_t free_count;        /* total number of my_free calls */
    size_t split_count;       /* how many times a block was split */
    size_t coalesce_count;    /* how many times adjacent free blocks were merged */
} allocator_stats_t;

/* Initializes the allocator with a fixed-size memory pool. Must be called once. */
int allocator_init(size_t pool_size);

/* Allocates `size` bytes from the pool. Returns NULL if no fit is found. */
void *my_malloc(size_t size);

/* Returns a previously allocated block to the pool, coalescing with neighbors. */
void my_free(void *ptr);

/* Fills in current allocator statistics. */
void allocator_get_stats(allocator_stats_t *out);

/* Prints a human-readable snapshot of every block in the pool, in order. */
void allocator_dump(void);

/* Releases the underlying pool. */
void allocator_destroy(void);

#endif
