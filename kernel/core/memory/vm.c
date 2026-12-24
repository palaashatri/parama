#include "parama/vm.h"
#include <stddef.h>
/* Physical addresses above this do not fit a four level entry on either CPU. */
#define PHYSICAL_LIMIT (UINT64_C(1) << 48)
/* Limine memory map types beyond the usable one that limine_min.h names. */
enum { ACPI_RECLAIMABLE = 2, ACPI_NVS = 3, BOOTLOADER_RECLAIMABLE = 5, EXECUTABLE_AND_MODULES = 6,
       SCREEN = 7, RESERVED_MAPPED = 8 };

static uint64_t *table_at(const vm_t *vm, uint64_t phys) {
    return (uint64_t *)(uintptr_t)(phys + vm->frames->hhdm_offset);
}
static unsigned slot(uint64_t virt, unsigned level) { return (unsigned)(virt >> (39 - 9 * level)) & 511u; }

/* The entry that maps virt, or null. *level is 2 for a block, 3 for a page. */
static uint64_t *leaf_of(const vm_t *vm, uint64_t virt, unsigned *level) {
    uint64_t at = vm->root;
    for (unsigned l = 0; l < 4; ++l) {
        uint64_t *entry = &table_at(vm, at)[slot(virt, l)];
        if (!arch_pte_present(*entry)) return NULL;
        if (l == 3 || (l == 2 && arch_pte_is_block(*entry))) { *level = l; return entry; }
        at = arch_pte_address(*entry, false);
    }
    return NULL;
}
/* Writes a leaf at level 2 or 3, adding tables on the way. False if the place is
 * taken or there is no frame for a table. */
static bool set_leaf(vm_t *vm, uint64_t virt, uint64_t leaf, unsigned leaf_level) {
    uint64_t at = vm->root;
    for (unsigned l = 0; l < leaf_level; ++l) {
        uint64_t *entry = &table_at(vm, at)[slot(virt, l)];
        if (!arch_pte_present(*entry)) {
            uint64_t frame = 0;
            if (!frames_alloc(vm->frames, &frame)) return false; /* zeroed */
            *entry = arch_pte_table(frame);
        } else if (l == 2 && arch_pte_is_block(*entry)) {
            return false;
        }
        at = arch_pte_address(*entry, false);
    }
    uint64_t *entry = &table_at(vm, at)[slot(virt, leaf_level)];
    if (arch_pte_present(*entry)) return false;
    *entry = leaf;
    return true;
}
/* Whether nothing at all, not even an empty table, sits at the block's place. */
static bool block_place_free(const vm_t *vm, uint64_t virt) {
    uint64_t at = vm->root;
    for (unsigned l = 0; l < 3; ++l) {
        uint64_t entry = table_at(vm, at)[slot(virt, l)];
        if (!arch_pte_present(entry)) return true;
        if (l == 2) return false;
        at = arch_pte_address(entry, false);
    }
    return false;
}
/* Clears the leaves that cover length bytes at virt, all of which are mapped. */
static void remove_leaves(vm_t *vm, uint64_t virt, uint64_t length) {
    for (uint64_t done = 0; done < length;) {
        unsigned level = 3;
        uint64_t *entry = leaf_of(vm, virt + done, &level);
        if (entry != NULL) {
            *entry = 0;
            arch_mapping_removed(virt + done);
        }
        done += level == 2 ? VM_BLOCK : VM_PAGE;
    }
}

bool vm_init(vm_t *vm, frames_t *frames) {
    uint64_t root = 0, user_root = 0;
    if (!vm || !frames || !frames_alloc(frames, &root)) return false;
    if (!frames_alloc(frames, &user_root)) {
        frames_free(frames, root);
        return false;
    }
    *vm = (vm_t){ .root = root, .user_root = user_root, .frames = frames };
    return true;
}

static bool valid_range(uint64_t virt, uint64_t phys, uint64_t size, unsigned flags) {
    if ((flags & ~(unsigned)(VM_WRITE | VM_EXEC | VM_DEVICE | VM_FRAMEBUFFER)) != 0) return false;
    if ((flags & VM_EXEC) && (flags & (VM_WRITE | VM_DEVICE | VM_FRAMEBUFFER))) return false;
    if ((flags & VM_DEVICE) && (flags & VM_FRAMEBUFFER)) return false;
    if (size == 0 || ((virt | phys | size) & (VM_PAGE - 1)) != 0) return false;
    if (virt < arch_kernel_base() || size - 1 > UINT64_MAX - virt) return false;
    return phys < PHYSICAL_LIMIT && size <= PHYSICAL_LIMIT - phys;
}

bool vm_map(vm_t *vm, uint64_t virt, uint64_t phys, uint64_t size, unsigned flags) {
    if (!vm || !valid_range(virt, phys, size, flags)) return false;
    for (uint64_t done = 0; done < size;) {
        uint64_t v = virt + done, p = phys + done;
        bool block = ((v | p) & (VM_BLOCK - 1)) == 0 && size - done >= VM_BLOCK && block_place_free(vm, v);
        if (!set_leaf(vm, v, arch_pte_leaf(p, flags, block), block ? 2 : 3)) {
            remove_leaves(vm, virt, done);
            return false;
        }
        done += block ? VM_BLOCK : VM_PAGE;
    }
    arch_mapping_added();
    return true;
}

bool vm_unmap(vm_t *vm, uint64_t virt) {
    unsigned level = 0;
    if (!vm || (virt & (VM_PAGE - 1)) != 0) return false;
    uint64_t *entry = leaf_of(vm, virt, &level);
    if (entry == NULL || level != 3) return false;
    *entry = 0;
    arch_mapping_removed(virt);
    return true;
}

bool vm_lookup(const vm_t *vm, uint64_t virt, uint64_t *phys, unsigned *flags) {
    unsigned level = 0;
    if (!vm || !phys || !flags) return false;
    const uint64_t *entry = leaf_of(vm, virt, &level);
    if (entry == NULL) return false;
    bool block = level == 2;
    *phys = arch_pte_address(*entry, block) + (virt & ((block ? VM_BLOCK : VM_PAGE) - 1));
    *flags = arch_pte_flags(*entry, block);
    return true;
}

/* The regions Limine maps at base revision 4 and later; nothing else is ours to
 * read through the direct map. */
static bool reachable(uint64_t type) {
    switch (type) {
        case LIMINE_MEMMAP_USABLE:
        case ACPI_RECLAIMABLE:
        case ACPI_NVS:
        case BOOTLOADER_RECLAIMABLE:
        case EXECUTABLE_AND_MODULES:
        case SCREEN:
        case RESERVED_MAPPED:
            return true;
        default:
            return false;
    }
}

/* Whether virt is mapped, and in *span the size of the aligned area around it
 * that the answer holds for. */
static bool taken_at(const vm_t *vm, uint64_t virt, uint64_t *span) {
    uint64_t at = vm->root;
    for (unsigned l = 0; ; ++l) {
        uint64_t entry = table_at(vm, at)[slot(virt, l)];
        *span = UINT64_C(1) << (39 - 9 * l);
        if (!arch_pte_present(entry)) return false;
        if (l == 3 || (l == 2 && arch_pte_is_block(entry))) return true;
        at = arch_pte_address(entry, false);
    }
}
/* Maps whatever in [start, end) of physical memory is not mapped yet. */
static bool map_the_rest(vm_t *vm, uint64_t offset, uint64_t start, uint64_t end, unsigned flags) {
    uint64_t hole = start;
    for (uint64_t at = start; at < end;) {
        uint64_t span = VM_PAGE;
        bool taken = taken_at(vm, offset + at, &span);
        uint64_t next = at + span - ((offset + at) & (span - 1));
        if (next > end) next = end;
        if (taken) {
            if (hole < at && !vm_map(vm, offset + hole, hole, at - hole, flags)) return false;
            hole = next;
        }
        at = next;
    }
    return hole >= end || vm_map(vm, offset + hole, hole, end - hole, flags);
}

bool vm_map_image(vm_t *vm, const vm_image_t *image) {
    if (!vm || !image || !image->segments || (image->guard_count != 0 && !image->guards)) return false;
    for (uint64_t i = 0; i < image->segment_count; ++i) {
        vm_segment_t part = image->segments[i];
        if (part.start >= part.end || ((part.start | part.end) & (VM_PAGE - 1)) != 0
            || part.start < image->virt_base) return false;
        for (uint64_t at = part.start; at < part.end;) {
            uint64_t stop = part.end; /* the next guard page, or the end */
            for (uint64_t g = 0; g < image->guard_count; ++g)
                if (image->guards[g] >= at && image->guards[g] < stop) stop = image->guards[g];
            if (stop > at) {
                uint64_t phys = image->phys_base + (at - image->virt_base);
                if (!vm_map(vm, at, phys, stop - at, part.flags)) return false;
                if (!(part.flags & VM_WRITE) && !vm_map(vm, image->hhdm_offset + phys, phys, stop - at, 0))
                    return false;
            }
            at = stop == part.end ? part.end : stop + VM_PAGE;
        }
    }
    return true;
}

bool vm_map_memory(vm_t *vm, const struct limine_memmap_response *map, uint64_t offset) {
    if (!vm || !map || !map->entries) return false;
    /* The screen first, so that a page it shares keeps the screen's caching. */
    for (int pass = 0; pass < 2; ++pass) {
        for (uint64_t i = 0; i < map->entry_count; ++i) {
            const struct limine_memmap_entry *e = map->entries[i];
            if (!e) return false;
            bool screen = e->type == SCREEN;
            if (screen != (pass == 0) || !reachable(e->type) || e->length == 0) continue;
            if (e->base >= PHYSICAL_LIMIT || e->length > PHYSICAL_LIMIT - e->base) return false;
            /* Regions may share their first and last pages. */
            uint64_t start = e->base & ~(VM_PAGE - 1);
            uint64_t end = (e->base + e->length + VM_PAGE - 1) & ~(VM_PAGE - 1);
            if (!map_the_rest(vm, offset, start, end, VM_WRITE | (screen ? VM_FRAMEBUFFER : 0u))) return false;
        }
    }
    return true;
}
