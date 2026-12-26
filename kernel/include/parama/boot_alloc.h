#ifndef PARAMA_BOOT_ALLOC_H
#define PARAMA_BOOT_ALLOC_H
#include <stdint.h>
#include <stdbool.h>
#include "limine_min.h"
/* Boot-only, monotonic, single-core frame source: not a production PMM. */
typedef struct {
    uint64_t base;
    uint64_t end;
    uint64_t cursor;
} boot_range_t;
#define BOOT_ALLOC_MAX_RANGES 128
/* State is caller-owned to support deterministic host-side unit tests. */
typedef struct {
    boot_range_t ranges[BOOT_ALLOC_MAX_RANGES];
    uint64_t count;
    uint64_t free_pages;
    uint64_t page_size;
} boot_allocator_t;
/* page_size is a power of two, at least 4096. Fails if a usable entry shares any
 * memory with another entry. */
bool boot_allocator_init(boot_allocator_t *alloc, const struct limine_memmap_response *map, uint64_t page_size);
bool boot_alloc_frame(boot_allocator_t *alloc, uint64_t *physical_address);
/* That many frames next to each other. */
bool boot_alloc_contiguous(boot_allocator_t *alloc, uint64_t pages, uint64_t *physical_address);
#endif
