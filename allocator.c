#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allocator.h"

/*
 * Design notes:
 *
 * We request one large chunk of memory up front (malloc, standing in for
 * sbrk/mmap) and then manage it ourselves with an explicit doubly linked
 * list of block headers. Every block, free or allocated, has a header
 * immediately before its usable memory. This mirrors how real allocators
 * (dlmalloc, ptmalloc) track blocks, minus their size-class bucketing.
 *
 * Allocation strategy: first-fit. We walk the list from the start and
 * take the first free block big enough. If that block is much bigger
 * than requested, we split it so the remainder stays available.
 *
 * Freeing: we mark the block free, then check both neighbors and merge
 * (coalesce) with any that are also free, so freed memory doesn't stay
 * fragmented into many small unusable pieces.
 */

static char *pool = NULL;
static size_t pool_size = 0;
static block_header_t *head = NULL;

static allocator_stats_t stats;

#define HEADER_SIZE sizeof(block_header_t)
#define ALIGN 8
#define ALIGN_UP(n) (((n) + (ALIGN - 1)) & ~(ALIGN - 1))

int allocator_init(size_t requested_size) {
    pool_size = ALIGN_UP(requested_size);
    pool = malloc(pool_size);
    if (!pool) return -1;

    head = (block_header_t *)pool;
    head->size = pool_size - HEADER_SIZE;
    head->free = 1;
    head->next = NULL;
    head->prev = NULL;

    memset(&stats, 0, sizeof(stats));
    stats.total_pool_size = pool_size;
    stats.bytes_free = head->size;
    return 0;
}

static block_header_t *find_first_fit(size_t size) {
    block_header_t *cur = head;
    while (cur) {
        if (cur->free && cur->size >= size) return cur;
        cur = cur->next;
    }
    return NULL;
}

static void split_block(block_header_t *blk, size_t size) {
    /* Only split if the leftover is big enough to hold another header
       plus a minimal payload - otherwise we'd create an unusable sliver. */
    size_t remaining = blk->size - size;
    if (remaining <= HEADER_SIZE + ALIGN) return;

    char *new_block_addr = (char *)blk + HEADER_SIZE + size;
    block_header_t *new_block = (block_header_t *)new_block_addr;
    new_block->size = remaining - HEADER_SIZE;
    new_block->free = 1;
    new_block->next = blk->next;
    new_block->prev = blk;
    if (blk->next) blk->next->prev = new_block;
    blk->next = new_block;

    blk->size = size;
    stats.split_count++;
}

void *my_malloc(size_t size) {
    if (size == 0 || !head) return NULL;
    size = ALIGN_UP(size);

    block_header_t *blk = find_first_fit(size);
    if (!blk) return NULL; /* pool exhausted / too fragmented */

    split_block(blk, size);
    blk->free = 0;

    stats.bytes_allocated += blk->size;
    stats.bytes_free -= blk->size;
    stats.alloc_count++;

    return (char *)blk + HEADER_SIZE;
}

static void coalesce(block_header_t *blk) {
    if (blk->next && blk->next->free) {
        blk->size += HEADER_SIZE + blk->next->size;
        block_header_t *dead = blk->next;
        blk->next = dead->next;
        if (dead->next) dead->next->prev = blk;
        stats.coalesce_count++;
    }
    if (blk->prev && blk->prev->free) {
        blk->prev->size += HEADER_SIZE + blk->size;
        blk->prev->next = blk->next;
        if (blk->next) blk->next->prev = blk->prev;
        stats.coalesce_count++;
    }
}

void my_free(void *ptr) {
    if (!ptr) return;
    block_header_t *blk = (block_header_t *)((char *)ptr - HEADER_SIZE);

    stats.bytes_allocated -= blk->size;
    stats.bytes_free += blk->size;
    stats.free_count++;

    blk->free = 1;
    coalesce(blk);
}

void allocator_get_stats(allocator_stats_t *out) {
    if (out) *out = stats;
}

void allocator_dump(void) {
    block_header_t *cur = head;
    int i = 0;
    printf("---- allocator pool dump ----\n");
    while (cur) {
        printf("  block %d: addr=%p size=%zu %s\n",
               i++, (void *)cur, cur->size, cur->free ? "FREE" : "USED");
        cur = cur->next;
    }
    printf("------------------------------\n");
}

void allocator_destroy(void) {
    free(pool);
    pool = NULL;
    head = NULL;
}
