#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parama/frames.h"

/* Physical memory is a host buffer that starts at this pretend address. */
#define BASE UINT64_C(0x100000)
#define SLOTS 512u

typedef struct {
    uint8_t *memory;
    uint64_t page;
    uint64_t offset; /* what the kernel would call the HHDM offset */
    struct limine_memmap_entry entry[4];
    struct limine_memmap_entry *list[4];
    struct limine_memmap_response map;
    boot_allocator_t boot;
    frames_t frames;
} machine_t;

/* Pages 0..299 usable, 300..319 reserved, 320..511 usable. */
static void build(machine_t *m, uint64_t page) {
    memset(m, 0, sizeof *m);
    m->page = page;
    m->memory = malloc(SLOTS * page);
    assert(m->memory);
    memset(m->memory, 0xa5, SLOTS * page);
    m->offset = (uint64_t)(uintptr_t)m->memory - BASE;
    m->entry[0] = (struct limine_memmap_entry){ BASE, 300 * page, LIMINE_MEMMAP_USABLE };
    m->entry[1] = (struct limine_memmap_entry){ BASE + 300 * page, 20 * page, 1 };
    m->entry[2] = (struct limine_memmap_entry){ BASE + 320 * page, 192 * page, LIMINE_MEMMAP_USABLE };
    for (unsigned i = 0; i < 3; ++i) m->list[i] = &m->entry[i];
    m->map.entry_count = 3;
    m->map.entries = m->list;
    assert(boot_allocator_init(&m->boot, &m->map, page));
}
static unsigned slot_of(const machine_t *m, uint64_t phys) {
    assert(phys >= BASE && (phys - BASE) % m->page == 0);
    uint64_t slot = (phys - BASE) / m->page;
    assert(slot < SLOTS && !(slot >= 300 && slot < 320));
    return (unsigned)slot;
}
static bool all_zero(const machine_t *m, uint64_t phys) {
    const uint8_t *p = m->memory + (phys - BASE);
    for (uint64_t i = 0; i < m->page; ++i) if (p[i]) return false;
    return true;
}

static void lifecycle_test(uint64_t page) {
    static machine_t m;
    build(&m, page);
    uint64_t early = 0;
    assert(boot_alloc_frame(&m.boot, &early)); /* taken before the hand-over */
    assert(frames_init(&m.frames, &m.boot, m.offset));
    assert(m.frames.total_count == 492);
    /* One boot frame and one bitmap frame are gone for good. */
    assert(m.frames.free_count == 490);
    uint64_t phys = 0;
    assert(!boot_alloc_frame(&m.boot, &phys));              /* boot allocator retired */
    assert(!frames_free(&m.frames, early));                 /* boot's frames are pinned */
    assert(!frames_free(&m.frames, BASE + page));           /* so is the bitmap */

    static uint64_t got[SLOTS];
    static bool seen[SLOTS];
    memset(seen, 0, sizeof seen);
    unsigned n = 0;
    while (frames_alloc(&m.frames, &got[n])) {
        unsigned slot = slot_of(&m, got[n]);
        assert(slot >= 2 && !seen[slot]);
        seen[slot] = true;
        assert(all_zero(&m, got[n]));
        memset(m.memory + (got[n] - BASE), 0x5a, m.page);
        ++n;
    }
    assert(n == 490 && m.frames.free_count == 0);
    phys = 7;
    assert(!frames_alloc(&m.frames, &phys) && phys == 7);

    assert(!frames_free(&m.frames, got[5] + 1));            /* not a frame address */
    assert(!frames_free(&m.frames, BASE + 310 * page));     /* reserved */
    assert(!frames_free(&m.frames, BASE - page));
    assert(!frames_free(&m.frames, BASE + SLOTS * page));
    assert(!frames_free(&m.frames, UINT64_MAX - page + 1));
    assert(frames_free(&m.frames, got[5]));
    assert(!frames_free(&m.frames, got[5]));                /* double free */
    assert(m.frames.free_count == 1);
    assert(frames_alloc(&m.frames, &phys) && phys == got[5]);
    assert(all_zero(&m, phys));                             /* old contents are gone */
    free(m.memory);
}

static void stress_test(void) {
    static machine_t m;
    build(&m, 4096);
    assert(frames_init(&m.frames, &m.boot, m.offset));
    static bool held[SLOTS];
    static uint64_t owned[SLOTS];
    unsigned count = 0;
    const uint64_t start_free = m.frames.free_count;
    uint32_t r = 2463534242u;
    for (unsigned step = 0; step < 200000; ++step) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        if (count == 0 || (r % 100u) < ((step / 5000) % 2 ? 40u : 60u)) {
            uint64_t phys = 0;
            if (!frames_alloc(&m.frames, &phys)) { assert(count == start_free); continue; }
            unsigned slot = slot_of(&m, phys);
            assert(!held[slot]);
            held[slot] = true;
            owned[count++] = phys;
        } else {
            unsigned pick = (r >> 8) % count;
            uint64_t phys = owned[pick];
            owned[pick] = owned[--count];
            assert(frames_free(&m.frames, phys));
            assert(!frames_free(&m.frames, phys));
            held[slot_of(&m, phys)] = false;
        }
        assert(m.frames.free_count == start_free - count);
    }
    free(m.memory);
}

static void refusal_test(void) {
    static machine_t m;
    build(&m, 4096);
    assert(!frames_init(NULL, &m.boot, m.offset));
    assert(!frames_init(&m.frames, NULL, m.offset));
    assert(!frames_init(&m.frames, &m.boot, UINT64_MAX - BASE)); /* the offset would wrap */
    assert(!frames_alloc(&m.frames, &(uint64_t){0}));            /* a failed init gives nothing */
    assert(!frames_free(&m.frames, BASE));
    boot_allocator_t empty = {0};
    assert(!frames_init(&m.frames, &empty, m.offset));
    free(m.memory);
}

/* Random memory maps: whatever is accepted, a frame handed out lies in a usable
 * entry and in no other entry. */
static void random_map_test(void) {
    enum { PAGES = 64 };
    static uint8_t memory[PAGES * 4096];
    const uint64_t offset = (uint64_t)(uintptr_t)memory - BASE;
    uint32_t r = 88172645u;
    unsigned accepted = 0;
    for (unsigned round = 0; round < 20000; ++round) {
        struct limine_memmap_entry entry[5];
        struct limine_memmap_entry *list[5];
        unsigned count = 1 + r % 5u;
        for (unsigned i = 0; i < count; ++i) {
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            uint64_t base = r % (48u * 4096u);
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            entry[i] = (struct limine_memmap_entry){ BASE + base, r % (16u * 4096u), (r >> 20) % 3u };
            list[i] = &entry[i];
        }
        struct limine_memmap_response map = { .entry_count = count, .entries = list };
        static boot_allocator_t boot;
        static frames_t frames;
        if (!boot_allocator_init(&boot, &map, 4096) || !frames_init(&frames, &boot, offset)) continue;
        ++accepted;
        uint64_t phys = 0;
        while (frames_alloc(&frames, &phys)) {
            unsigned inside = 0;
            for (unsigned i = 0; i < count; ++i) {
                bool overlaps = entry[i].length && phys < entry[i].base + entry[i].length && entry[i].base < phys + 4096;
                if (!overlaps) continue;
                assert(entry[i].type == LIMINE_MEMMAP_USABLE);
                assert(phys >= entry[i].base && phys + 4096 <= entry[i].base + entry[i].length);
                ++inside;
            }
            assert(inside == 1);
        }
    }
    assert(accepted > 1000);
}

int main(void) {
    lifecycle_test(4096);
    lifecycle_test(16384);
    stress_test();
    refusal_test();
    random_map_test();
    puts("[UNIT][PASS] memory: frame manager, 200000 operations and 20000 random maps");
    return 0;
}
