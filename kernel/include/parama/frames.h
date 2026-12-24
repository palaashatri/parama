#ifndef PARAMA_FRAMES_H
#define PARAMA_FRAMES_H
/* The physical frame manager. It takes over from the boot allocator: frames
 * that one has handed out stay allocated for good. Single core, and callers
 * keep interrupts off. */
#include <stdint.h>
#include <stdbool.h>
#include "parama/boot_alloc.h"
typedef struct {
    uint64_t base;   /* physical address of the first frame */
    uint64_t count;  /* frames in this range */
    uint64_t first;  /* index of its first bit in the bitmap */
    uint64_t pinned; /* frames from base that boot code owns for good */
} frame_range_t;
typedef struct {
    frame_range_t ranges[BOOT_ALLOC_MAX_RANGES];
    uint64_t range_count;
    uint64_t *used;  /* one bit per frame, set while allocated */
    uint64_t words;  /* length of used */
    uint64_t next;   /* word where the next search starts */
    uint64_t page_size;
    uint64_t hhdm_offset;
    uint64_t free_count, total_count;
} frames_t;
/* Builds the bitmap in memory taken from boot, which hands out nothing after a
 * success. hhdm_offset plus a physical address must reach that memory. */
bool frames_init(frames_t *frames, boot_allocator_t *boot, uint64_t hhdm_offset);
/* A zeroed frame. False, leaving *phys alone, when none is free. */
bool frames_alloc(frames_t *frames, uint64_t *phys);
/* False for anything that is not an allocated, unpinned frame. */
bool frames_free(frames_t *frames, uint64_t phys);
#endif
