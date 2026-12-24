#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "parama/boot_alloc.h"
static void basic_test(void) {
    struct limine_memmap_entry usable1 = { .base = 0x1003, .length = 0x3000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry reserved = { .base = 0x9000, .length = 0x1000, .type = 1 };
    struct limine_memmap_entry usable2 = { .base = 0x10000, .length = 0x2000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry *entries[] = { &usable1, &reserved, &usable2 };
    struct limine_memmap_response map = { .entry_count = 3, .entries = entries };
    boot_allocator_t allocator = {0};
    assert(boot_allocator_init(&allocator, &map, 4096));
    assert(allocator.free_pages == 4);  /* 0x2000,0x3000,0x10000,0x11000 */
    const uint64_t expected[] = { 0x2000, 0x3000, 0x10000, 0x11000 };
    for (unsigned i = 0; i < 4; ++i) {
        uint64_t phys = 0;
        assert(boot_alloc_frame(&allocator, &phys));
        assert(phys == expected[i]);
        assert((phys % 4096) == 0);
    }
    uint64_t addr = 5;
    assert(!boot_alloc_frame(&allocator, &addr));
    assert(addr == 5);
    assert(allocator.free_pages == 0);
}
static void error_test(void) {
    boot_allocator_t allocator = {0};
    struct limine_memmap_entry wrapped = { .base = UINT64_MAX - 0xfff, .length = 0x4000, .type = 0 };
    struct limine_memmap_entry *entries[] = { &wrapped };
    struct limine_memmap_response map = { .entry_count = 1, .entries = entries };
    assert(!boot_allocator_init(&allocator, &map, 4096));
    wrapped.base = 0x123; wrapped.length = 0x400;
    assert(!boot_allocator_init(&allocator, &map, 4096));
    assert(!boot_alloc_frame(&allocator, &(uint64_t){0}));
    assert(!boot_allocator_init(NULL, &map, 4096));
    assert(!boot_allocator_init(&allocator, NULL, 4096));
    assert(!boot_alloc_frame(NULL, &(uint64_t){0}));
    assert(!boot_alloc_frame(&allocator, NULL));
}
static void page_size_test(void) {
    struct limine_memmap_entry usable = { .base = 0x1000, .length = 0xc000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry *entries[] = { &usable };
    struct limine_memmap_response map = { .entry_count = 1, .entries = entries };
    boot_allocator_t allocator = {0};
    assert(boot_allocator_init(&allocator, &map, 16384));
    assert(allocator.free_pages == 2);  /* 0x4000 and 0x8000; 0xc000 is cut short */
    uint64_t phys = 0;
    assert(boot_alloc_frame(&allocator, &phys) && phys == 0x4000);
    const uint64_t bad[] = { 0, 1, 2048, 4097, 12288 };
    for (unsigned i = 0; i < 5; ++i) assert(!boot_allocator_init(&allocator, &map, bad[i]));
}
static void contiguous_test(void) {
    struct limine_memmap_entry small = { .base = 0x1000, .length = 0x2000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry large = { .base = 0x10000, .length = 0x4000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry *entries[] = { &small, &large };
    struct limine_memmap_response map = { .entry_count = 2, .entries = entries };
    boot_allocator_t allocator = {0};
    assert(boot_allocator_init(&allocator, &map, 4096));
    uint64_t phys = 0;
    assert(!boot_alloc_contiguous(&allocator, 5, &phys));
    assert(!boot_alloc_contiguous(&allocator, 0, &phys));
    assert(!boot_alloc_contiguous(&allocator, UINT64_MAX, &phys));
    assert(boot_alloc_contiguous(&allocator, 3, &phys) && phys == 0x10000);
    assert(allocator.free_pages == 3);
    assert(boot_alloc_frame(&allocator, &phys) && phys == 0x1000);
}
/* Firmware tables are not trusted: memory that two entries claim must never be
 * handed out. */
static void hostile_map_test(void) {
    boot_allocator_t allocator = {0};
    struct limine_memmap_entry a = { .base = 0x1000, .length = 0x4000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry b = { .base = 0x4000, .length = 0x1000, .type = LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry *entries[] = { &a, &b };
    struct limine_memmap_response map = { .entry_count = 2, .entries = entries };
    assert(!boot_allocator_init(&allocator, &map, 4096));    /* usable over usable */
    b.type = 1;
    assert(!boot_allocator_init(&allocator, &map, 4096));    /* usable over reserved */
    b.base = 0; b.length = UINT64_MAX;
    assert(!boot_allocator_init(&allocator, &map, 4096));    /* reserved that wraps over it */
    b.base = 0x5000; b.length = 0x1000;
    assert(boot_allocator_init(&allocator, &map, 4096));     /* touching is not overlapping */
    b.base = 0x2000; b.length = 0;
    assert(boot_allocator_init(&allocator, &map, 4096));     /* an empty entry claims nothing */
    a.base = UINT64_C(1) << 52; b.length = 0;
    assert(!boot_allocator_init(&allocator, &map, 4096));    /* beyond any physical address */
    struct limine_memmap_entry *with_null[] = { &a, NULL };
    a.base = 0x1000;
    map.entries = with_null;
    assert(!boot_allocator_init(&allocator, &map, 4096));
}
int main(void) {
    basic_test();
    error_test();
    page_size_test();
    contiguous_test();
    hostile_map_test();
    puts("[UNIT][PASS] memory: boot frame allocator");
    return 0;
}
