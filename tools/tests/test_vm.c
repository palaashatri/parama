/* Host tests for the shared page table code with one CPU's entry format. Built
 * twice by check.sh: with TEST_X86_64 and with TEST_ARM64. */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parama/vm.h"

#define BASE UINT64_C(0x100000)
#define KERNEL UINT64_C(0xffffffffa0000000)
#define MB (UINT64_C(1) << 20)
#define BIT(n) (UINT64_C(1) << (n))

typedef struct {
    uint8_t *memory;
    uint64_t offset;
    struct limine_memmap_entry entry;
    struct limine_memmap_entry *list[1];
    struct limine_memmap_response map;
    boot_allocator_t boot;
    frames_t frames;
    vm_t vm;
} machine_t;

/* Stand-ins for the parts that need a real CPU. */
static unsigned added, removed;
static uint64_t last_removed;
void arch_mapping_added(void) { ++added; }
void arch_mapping_removed(uint64_t virt) { ++removed; last_removed = virt; }

static void build(machine_t *m, uint64_t pages) {
    memset(m, 0, sizeof *m);
    m->memory = malloc(pages * VM_PAGE);
    assert(m->memory);
    memset(m->memory, 0xa5, pages * VM_PAGE);
    m->offset = (uint64_t)(uintptr_t)m->memory - BASE;
    m->entry = (struct limine_memmap_entry){ BASE, pages * VM_PAGE, LIMINE_MEMMAP_USABLE };
    m->list[0] = &m->entry;
    m->map.entry_count = 1;
    m->map.entries = m->list;
    assert(boot_allocator_init(&m->boot, &m->map, VM_PAGE));
    assert(frames_init(&m->frames, &m->boot, m->offset));
}
static uint64_t *table(const machine_t *m, uint64_t phys) { return (uint64_t *)(uintptr_t)(phys + m->offset); }
/* The raw entry that maps virt, as the CPU would read it. */
static uint64_t raw(const machine_t *m, uint64_t virt) {
    uint64_t at = m->vm.root;
    for (unsigned level = 0; level < 4; ++level) {
        uint64_t entry = table(m, at)[(virt >> (39 - 9 * level)) & 511];
        assert(arch_pte_present(entry));
        if (level == 3 || (level == 2 && arch_pte_is_block(entry))) return entry;
        at = arch_pte_address(entry, false);
    }
    return 0;
}
static void check(const machine_t *m, uint64_t virt, uint64_t phys, unsigned flags) {
    uint64_t found = 0;
    unsigned got = 99;
    assert(vm_lookup(&m->vm, virt, &found, &got) && found == phys && got == flags);
}
static bool mapped(const machine_t *m, uint64_t virt) {
    uint64_t phys;
    unsigned flags;
    return vm_lookup(&m->vm, virt, &phys, &flags);
}

static void encoding_test(void) {
    static machine_t m;
    build(&m, 64);
    assert(vm_init(&m.vm, &m.frames));
    const unsigned kinds[] = { 0, VM_WRITE, VM_EXEC, VM_WRITE | VM_DEVICE, VM_WRITE | VM_FRAMEBUFFER };
    for (unsigned i = 0; i < 5; ++i) {
        uint64_t virt = KERNEL + i * VM_PAGE, phys = UINT64_C(0x40000000) + i * VM_PAGE;
        assert(vm_map(&m.vm, virt, phys, VM_PAGE, kinds[i]));
        check(&m, virt, phys, kinds[i]);
        uint64_t e = raw(&m, virt);
        bool write = kinds[i] & VM_WRITE, exec = kinds[i] & VM_EXEC;
#ifdef TEST_X86_64
        assert(e & BIT(0));                       /* present */
        assert(!(e & BIT(2)));                    /* never for user programs */
        assert(!!(e & BIT(1)) == write);          /* writable */
        assert(!!(e & BIT(63)) == !exec);         /* no execute */
        assert(e & BIT(5));                       /* accessed already */
        unsigned pat = (unsigned)(!!(e & BIT(7)) << 2 | !!(e & BIT(4)) << 1 | !!(e & BIT(3)));
        assert(pat == ((kinds[i] & VM_DEVICE) ? 3u : (kinds[i] & VM_FRAMEBUFFER) ? 5u : 0u));
#else
        assert((e & 3) == 3);                     /* a page */
        assert(!(e & BIT(6)));                    /* never for user programs */
        assert(!!(e & BIT(7)) == !write);         /* read-only */
        assert(e & BIT(54));                      /* never executable by users */
        assert(!!(e & BIT(53)) == !exec);         /* nor by the kernel unless asked */
        assert(e & BIT(10));                      /* accessed already */
        unsigned attribute = (unsigned)(e >> 2) & 7;
        assert(attribute == ((kinds[i] & VM_DEVICE) ? 7u : (kinds[i] & VM_FRAMEBUFFER) ? 1u : 0u));
#endif
    }
    free(m.memory);
}

static void map_unmap_test(void) {
    static machine_t m;
    build(&m, 64);
    assert(vm_init(&m.vm, &m.frames));
    assert(m.vm.root != m.vm.user_root);
    for (unsigned i = 0; i < 512; ++i) assert(table(&m, m.vm.user_root)[i] == 0);
    assert(!mapped(&m, KERNEL));
    unsigned before = added;
    assert(vm_map(&m.vm, KERNEL, 0x7000000, 3 * VM_PAGE, VM_WRITE));
    assert(added > before);
    check(&m, KERNEL + 2 * VM_PAGE + 5, 0x7002005, VM_WRITE);
    before = removed;
    assert(vm_unmap(&m.vm, KERNEL + VM_PAGE));
    assert(removed == before + 1 && last_removed == KERNEL + VM_PAGE); /* the CPU was told */
    assert(mapped(&m, KERNEL) && !mapped(&m, KERNEL + VM_PAGE) && mapped(&m, KERNEL + 2 * VM_PAGE));
    assert(!vm_unmap(&m.vm, KERNEL + VM_PAGE));           /* already gone */
    assert(!vm_unmap(&m.vm, KERNEL + 64 * MB));           /* never there */
    assert(!vm_unmap(&m.vm, KERNEL + 1));                 /* unaligned */
    assert(vm_map(&m.vm, KERNEL + VM_PAGE, 0x9000000, VM_PAGE, 0));
    check(&m, KERNEL + VM_PAGE, 0x9000000, 0);
    free(m.memory);
}

static void block_test(void) {
    static machine_t m;
    build(&m, 64);
    assert(vm_init(&m.vm, &m.frames));
    uint64_t free_before = m.frames.free_count;
    /* A page, two whole blocks, a page: only the ends need a last level table. */
    assert(vm_map(&m.vm, KERNEL + VM_BLOCK - VM_PAGE, 0x40000000 + VM_BLOCK - VM_PAGE,
                  2 * VM_BLOCK + 2 * VM_PAGE, VM_WRITE));
    assert(free_before - m.frames.free_count == 4); /* levels 1 and 2, two level 3 */
    check(&m, KERNEL + VM_BLOCK + 0x12345, 0x40000000 + VM_BLOCK + 0x12345, VM_WRITE);
    check(&m, KERNEL + 3 * VM_BLOCK, 0x40000000 + 3 * VM_BLOCK, VM_WRITE);
    assert(arch_pte_is_block(raw(&m, KERNEL + VM_BLOCK)));
    assert(!vm_unmap(&m.vm, KERNEL + VM_BLOCK));                               /* part of a block */
    assert(!vm_map(&m.vm, KERNEL + VM_BLOCK + VM_PAGE, 0x5000, VM_PAGE, 0));   /* inside a block */
    assert(!vm_map(&m.vm, KERNEL + 3 * VM_BLOCK - VM_BLOCK, 0, 2 * VM_BLOCK, 0));
    free(m.memory);
}

static void refusal_test(void) {
    static machine_t m;
    build(&m, 64);
    assert(vm_init(&m.vm, &m.frames));
    assert(vm_map(&m.vm, KERNEL, 0x1000, VM_PAGE, VM_WRITE));
    uint64_t free_before = m.frames.free_count;
    const struct { uint64_t virt, phys, size; unsigned flags; } bad[] = {
        { KERNEL + 1, 0x1000, VM_PAGE, 0 },
        { KERNEL + VM_PAGE, 0x1001, VM_PAGE, 0 },
        { KERNEL + VM_PAGE, 0x1000, VM_PAGE - 1, 0 },
        { KERNEL + VM_PAGE, 0x1000, 0, 0 },
        { KERNEL + VM_PAGE, 0x1000, VM_PAGE, VM_WRITE | VM_EXEC },
        { KERNEL + VM_PAGE, 0x1000, VM_PAGE, VM_DEVICE | VM_EXEC },
        { KERNEL + VM_PAGE, 0x1000, VM_PAGE, VM_DEVICE | VM_FRAMEBUFFER },
        { KERNEL + VM_PAGE, 0x1000, VM_PAGE, 16u },
        { 0, 0x1000, VM_PAGE, 0 },                          /* the user half */
        { UINT64_C(0x00007ffffffff000), 0x1000, VM_PAGE, 0 },
        { UINT64_C(0xfffffffffffff000), 0x1000, 2 * VM_PAGE, 0 }, /* wraps */
        { KERNEL + VM_PAGE, UINT64_C(1) << 48, VM_PAGE, 0 },
        { KERNEL + VM_PAGE, (UINT64_C(1) << 48) - VM_PAGE, 2 * VM_PAGE, 0 },
        { KERNEL, 0x2000, VM_PAGE, VM_WRITE },              /* already mapped */
        { KERNEL - VM_PAGE, 0x2000, 3 * VM_PAGE, 0 },       /* overlaps halfway */
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        assert(!vm_map(&m.vm, bad[i].virt, bad[i].phys, bad[i].size, bad[i].flags));
    assert(!mapped(&m, KERNEL - VM_PAGE) && !mapped(&m, KERNEL + VM_PAGE)); /* nothing left behind */
    check(&m, KERNEL, 0x1000, VM_WRITE);
    assert(free_before - m.frames.free_count <= 3); /* at most tables for the address below */
    free(m.memory);
}

static void exhaustion_test(void) {
    static machine_t m;
    build(&m, 8);
    uint64_t phys;
    while (m.frames.free_count > 0) assert(frames_alloc(&m.frames, &phys));
    assert(!vm_init(&m.vm, &m.frames));
    free(m.memory);
    build(&m, 8);
    assert(vm_init(&m.vm, &m.frames));
    /* Far more table than 8 frames can hold: the call maps nothing at all. */
    assert(!vm_map(&m.vm, KERNEL, 0x1000, 64 * MB, 0));
    for (uint64_t at = 0; at < 64 * MB; at += VM_PAGE) assert(!mapped(&m, KERNEL + at));
    free(m.memory);
}

static void memory_map_test(void) {
    static machine_t m;
    build(&m, 2048);
    assert(vm_init(&m.vm, &m.frames));
    struct limine_memmap_entry e[] = {
        { 0x1000, 0x9f000, LIMINE_MEMMAP_USABLE },
        { 0xa0000, 0x60000, 1 /* reserved */ },
        { 0x100000, 0x300000, 5 /* bootloader reclaimable */ },
        { 0x400100, 0x800, 2 /* ACPI reclaimable */ },   /* shares a page... */
        { 0x400900, 0x800, 3 /* ACPI NVS */ },           /* ...with this one */
        { 0x500000, 0x1000, 4 /* bad */ },
        { 0x80000000, 0x400000, 7 /* framebuffer */ },
    };
    struct limine_memmap_entry *list[7];
    for (unsigned i = 0; i < 7; ++i) list[i] = &e[i];
    struct limine_memmap_response map = { .entry_count = 7, .entries = list };
    const uint64_t offset = UINT64_C(0xffff900000000000);
    assert(vm_map_memory(&m.vm, &map, offset));
    check(&m, offset + 0x1000, 0x1000, VM_WRITE);
    check(&m, offset + 0x3fffff, 0x3fffff, VM_WRITE);
    check(&m, offset + 0x400100, 0x400100, VM_WRITE);
    check(&m, offset + 0x401000, 0x401000, VM_WRITE);
    check(&m, offset + 0x80000000, 0x80000000, VM_WRITE | VM_FRAMEBUFFER);
    assert(!mapped(&m, offset) && !mapped(&m, offset + 0xa0000) && !mapped(&m, offset + 0x500000));
    struct limine_memmap_entry wild = { UINT64_MAX - 0x1000, 0x10000, LIMINE_MEMMAP_USABLE };
    struct limine_memmap_entry *wild_list[1] = { &wild };
    struct limine_memmap_response wild_map = { .entry_count = 1, .entries = wild_list };
    assert(!vm_map_memory(&m.vm, &wild_map, offset));
    free(m.memory);
}

/* RAM is mapped around what is already there, which keeps its permissions. */
static void memory_map_around_test(void) {
    static machine_t m;
    build(&m, 2048);
    assert(vm_init(&m.vm, &m.frames));
    const uint64_t offset = UINT64_C(0xffff900000000000);
    /* A read-only island in the middle of a region, as the kernel's own code is,
     * and one that is a whole block. */
    assert(vm_map(&m.vm, offset + 0x300000, 0x300000, 3 * VM_PAGE, 0));
    assert(vm_map(&m.vm, offset + 0x800000, 0x800000, VM_BLOCK, 0));
    struct limine_memmap_entry e = { 0x100000, 0x1000000, 6 /* executable and modules */ };
    struct limine_memmap_entry *list[1] = { &e };
    struct limine_memmap_response map = { .entry_count = 1, .entries = list };
    assert(vm_map_memory(&m.vm, &map, offset));
    check(&m, offset + 0x2ff000, 0x2ff000, VM_WRITE);
    check(&m, offset + 0x300000, 0x300000, 0);
    check(&m, offset + 0x302fff, 0x302fff, 0);
    check(&m, offset + 0x303000, 0x303000, VM_WRITE);
    check(&m, offset + 0x7fffff, 0x7fffff, VM_WRITE);
    check(&m, offset + 0x800000 + VM_BLOCK - 1, 0x800000 + VM_BLOCK - 1, 0);
    check(&m, offset + 0xa00000, 0xa00000, VM_WRITE);
    check(&m, offset + 0x10fffff, 0x10fffff, VM_WRITE);
    assert(!mapped(&m, offset + 0x1100000));
    free(m.memory);
}

static void image_test(void) {
    static machine_t m;
    build(&m, 2048);
    assert(vm_init(&m.vm, &m.frames));
    const uint64_t virt = UINT64_C(0xffffffff80000000), phys = 0x1000000;
    const uint64_t offset = UINT64_C(0xffff900000000000);
    const vm_segment_t parts[3] = {
        { virt, virt + 3 * VM_PAGE, VM_EXEC },
        { virt + 3 * VM_PAGE, virt + 5 * VM_PAGE, 0 },
        { virt + 5 * VM_PAGE, virt + 16 * VM_PAGE, VM_WRITE },
    };
    /* In no particular order; the last one ends its segment. */
    const uint64_t guards[3] = { virt + 12 * VM_PAGE, virt + 8 * VM_PAGE, virt + 15 * VM_PAGE };
    vm_image_t image = { parts, 3, guards, 3, virt, phys, offset };
    assert(vm_map_image(&m.vm, &image));
    check(&m, virt, phys, VM_EXEC);
    check(&m, virt + 3 * VM_PAGE, phys + 3 * VM_PAGE, 0);
    check(&m, virt + 5 * VM_PAGE, phys + 5 * VM_PAGE, VM_WRITE);
    for (unsigned page = 5; page < 16; ++page) {
        bool guard = page == 8 || page == 12 || page == 15;
        assert(mapped(&m, virt + page * VM_PAGE) == !guard);
    }
    assert(!mapped(&m, virt + 16 * VM_PAGE) && !mapped(&m, virt - VM_PAGE));
    /* No writable alias of code or constants; data is left for vm_map_memory. */
    check(&m, offset + phys, phys, 0);
    check(&m, offset + phys + 4 * VM_PAGE, phys + 4 * VM_PAGE, 0);
    assert(!mapped(&m, offset + phys + 5 * VM_PAGE));
    free(m.memory);

    const vm_segment_t bad[][1] = {
        { { virt, virt + VM_PAGE, VM_WRITE | VM_EXEC } },
        { { virt + 1, virt + VM_PAGE, 0 } },
        { { virt, virt + VM_PAGE + 1, 0 } },
        { { virt, virt, 0 } },
        { { virt + VM_PAGE, virt, 0 } },
        { { virt - VM_PAGE, virt + VM_PAGE, 0 } }, /* starts before the image */
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        build(&m, 64);
        assert(vm_init(&m.vm, &m.frames));
        vm_image_t wrong = { bad[i], 1, NULL, 0, virt, phys, offset };
        assert(!vm_map_image(&m.vm, &wrong));
        free(m.memory);
    }
}

static uint64_t next_random(void) {
    static uint64_t state = 0x70617261;
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    return state;
}
/* Random maps and unmaps over a few pages in two distant places, checked
 * against a plain table of what should be there. */
static void stress_test(void) {
    static machine_t m;
    build(&m, 64);
    assert(vm_init(&m.vm, &m.frames));
    static uint64_t expect[2][600]; /* 0: not mapped, else phys | flags | 16 */
    const uint64_t base[2] = { KERNEL, UINT64_C(0xffff900000000000) };
    const unsigned kinds[3] = { 0, VM_WRITE, VM_EXEC };
    for (unsigned op = 0; op < 100000; ++op) {
        unsigned where = next_random() & 1, page = next_random() % 600;
        uint64_t virt = base[where] + page * VM_PAGE;
        if (next_random() & 1) {
            unsigned count = 1 + next_random() % 4, flags = kinds[next_random() % 3];
            if (page + count > 600) count = 600 - page;
            uint64_t phys = (1 + next_random() % 100000) * VM_PAGE;
            bool clear = true;
            for (unsigned i = 0; i < count; ++i) clear = clear && !expect[where][page + i];
            assert(vm_map(&m.vm, virt, phys, count * VM_PAGE, flags) == clear);
            if (clear) for (unsigned i = 0; i < count; ++i) expect[where][page + i] = (phys + i * VM_PAGE) | flags | 16;
        } else {
            assert(vm_unmap(&m.vm, virt) == (expect[where][page] != 0));
            expect[where][page] = 0;
        }
        uint64_t phys = 0;
        unsigned flags = 0, probe = next_random() % 600;
        bool there = vm_lookup(&m.vm, base[where] + probe * VM_PAGE, &phys, &flags);
        assert(there == (expect[where][probe] != 0));
        if (there) assert((phys | flags | 16) == expect[where][probe]);
    }
    free(m.memory);
}

int main(void) {
    encoding_test();
    map_unmap_test();
    block_test();
    refusal_test();
    exhaustion_test();
    memory_map_test();
    memory_map_around_test();
    image_test();
    stress_test();
#ifdef TEST_X86_64
    puts("[UNIT][PASS] memory: page tables, x86-64 entry format");
#else
    puts("[UNIT][PASS] memory: page tables, ARM64 entry format");
#endif
    return 0;
}
