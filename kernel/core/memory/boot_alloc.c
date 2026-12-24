#include "parama/boot_alloc.h"
#include <stddef.h>
/* No x86-64 or ARM64 physical address needs more bits than this. */
#define PHYSICAL_LIMIT (UINT64_C(1) << 52)
/* True if any other entry claims part of entry i, which must not wrap. */
static bool claimed_twice(const struct limine_memmap_response *map, uint64_t i) {
    uint64_t base = map->entries[i]->base, end = base + map->entries[i]->length;
    for (uint64_t j = 0; j < map->entry_count; ++j) {
        const struct limine_memmap_entry *other = map->entries[j];
        if (j == i || !other || other->length == 0) continue;
        uint64_t other_end = other->length > UINT64_MAX - other->base ? UINT64_MAX : other->base + other->length;
        if (other->base < end && base < other_end) return true;
    }
    return false;
}
static bool scan(boot_allocator_t *alloc, const struct limine_memmap_response *map, uint64_t page_size) {
    if (!map || !map->entries || map->entry_count > 65536) return false;
    if (page_size < 4096 || page_size > PHYSICAL_LIMIT || (page_size & (page_size - 1)) != 0) return false;
    uint64_t total = 0;
    for (uint64_t i = 0; i < map->entry_count; ++i) {
        const struct limine_memmap_entry *e = map->entries[i];
        if (!e) return false;
        if (e->type != LIMINE_MEMMAP_USABLE || e->length == 0) continue;
        if (e->base >= PHYSICAL_LIMIT || e->length > PHYSICAL_LIMIT - e->base) return false;
        /* Neither sum can wrap: both terms are at most PHYSICAL_LIMIT. */
        uint64_t start = (e->base + page_size - 1) & ~(page_size - 1);
        uint64_t end = (e->base + e->length) & ~(page_size - 1);
        if (start >= end) continue;
        if (alloc->count == BOOT_ALLOC_MAX_RANGES || claimed_twice(map, i)) return false;
        alloc->ranges[alloc->count++] = (boot_range_t){ start, end, start };
        total += (end - start) / page_size; /* disjoint ranges: at most PHYSICAL_LIMIT */
    }
    alloc->free_pages = total;
    return total > 0;
}
bool boot_allocator_init(boot_allocator_t *alloc, const struct limine_memmap_response *map, uint64_t page_size) {
    if (!alloc) return false;
    alloc->count = 0;
    alloc->free_pages = 0;
    alloc->page_size = page_size;
    if (scan(alloc, map, page_size)) return true;
    alloc->count = 0; /* a rejected map hands out nothing */
    alloc->free_pages = 0;
    return false;
}
bool boot_alloc_contiguous(boot_allocator_t *alloc, uint64_t pages, uint64_t *physical_address) {
    if (!alloc || !physical_address || pages == 0) return false;
    for (uint64_t i = 0; i < alloc->count; ++i) {
        boot_range_t *r = &alloc->ranges[i];
        if (pages <= (r->end - r->cursor) / alloc->page_size) {
            *physical_address = r->cursor;
            r->cursor += pages * alloc->page_size;
            alloc->free_pages -= pages;
            return true;
        }
    }
    return false;
}
bool boot_alloc_frame(boot_allocator_t *alloc, uint64_t *physical_address) {
    return boot_alloc_contiguous(alloc, 1, physical_address);
}
