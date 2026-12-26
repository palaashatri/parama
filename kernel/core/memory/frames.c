#include "parama/frames.h"
#include <stddef.h>
static void mark(frames_t *f, uint64_t bit) { f->used[bit / 64] |= UINT64_C(1) << (bit % 64); }
bool frames_init(frames_t *frames, boot_allocator_t *boot, uint64_t hhdm_offset) {
    if (!frames) return false;
    /* Until the end of this function there is nothing to hand out or take back. */
    frames->range_count = 0;
    frames->free_count = 0;
    frames->total_count = 0;
    if (!boot || boot->count == 0 || boot->count > BOOT_ALLOC_MAX_RANGES) return false;
    uint64_t page = boot->page_size, total = 0;
    for (uint64_t i = 0; i < boot->count; ++i) {
        if (boot->ranges[i].end - 1 > UINT64_MAX - hhdm_offset) return false;
        total += (boot->ranges[i].end - boot->ranges[i].base) / page;
    }
    uint64_t words = (total + 63) / 64, bitmap = 0;
    if (!boot_alloc_contiguous(boot, (words * 8 + page - 1) / page, &bitmap)) return false;
    /* Volatile keeps the compiler from calling memset, which does not exist here. */
    volatile uint64_t *clear = (volatile uint64_t *)(uintptr_t)(bitmap + hhdm_offset);
    for (uint64_t i = 0; i < words; ++i) clear[i] = 0;
    frames->used = (uint64_t *)(uintptr_t)(bitmap + hhdm_offset);
    frames->words = words;
    frames->next = 0;
    frames->page_size = page;
    frames->hhdm_offset = hhdm_offset;
    for (uint64_t bit = total; bit < words * 64; ++bit) mark(frames, bit); /* no such frames */
    uint64_t first = 0, pinned_total = 0;
    for (uint64_t i = 0; i < boot->count; ++i) {
        boot_range_t *r = &boot->ranges[i];
        uint64_t count = (r->end - r->base) / page, pinned = (r->cursor - r->base) / page;
        frames->ranges[i] = (frame_range_t){ r->base, count, first, pinned };
        for (uint64_t bit = 0; bit < pinned; ++bit) mark(frames, first + bit);
        first += count;
        pinned_total += pinned;
        r->cursor = r->end; /* the boot allocator is finished */
    }
    boot->free_pages = 0;
    frames->range_count = boot->count;
    frames->total_count = total;
    frames->free_count = total - pinned_total;
    return true;
}
bool frames_alloc(frames_t *frames, uint64_t *phys) {
    if (!frames || !phys || frames->free_count == 0) return false;
    for (uint64_t i = 0; i < frames->words; ++i) {
        uint64_t word = (frames->next + i) % frames->words;
        if (frames->used[word] == UINT64_MAX) continue;
        uint64_t bit = word * 64;
        while (frames->used[word] & (UINT64_C(1) << (bit % 64))) ++bit;
        for (uint64_t r = 0; r < frames->range_count; ++r) {
            const frame_range_t *range = &frames->ranges[r];
            if (bit - range->first >= range->count) continue;
            uint64_t found = range->base + (bit - range->first) * frames->page_size;
            volatile uint64_t *clear = (volatile uint64_t *)(uintptr_t)(found + frames->hhdm_offset);
            for (uint64_t n = 0; n < frames->page_size / 8; ++n) clear[n] = 0;
            mark(frames, bit);
            frames->next = word;
            --frames->free_count;
            *phys = found;
            return true;
        }
    }
    return false;
}
bool frames_free(frames_t *frames, uint64_t phys) {
    if (!frames || frames->range_count == 0 || (phys & (frames->page_size - 1)) != 0) return false;
    for (uint64_t r = 0; r < frames->range_count; ++r) {
        const frame_range_t *range = &frames->ranges[r];
        if (phys < range->base) continue;
        uint64_t index = (phys - range->base) / frames->page_size;
        if (index >= range->count) continue;
        uint64_t bit = range->first + index;
        if (index < range->pinned || !(frames->used[bit / 64] & (UINT64_C(1) << (bit % 64)))) return false;
        frames->used[bit / 64] &= ~(UINT64_C(1) << (bit % 64));
        ++frames->free_count;
        return true;
    }
    return false;
}
