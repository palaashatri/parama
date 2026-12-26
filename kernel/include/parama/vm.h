#ifndef PARAMA_VM_H
#define PARAMA_VM_H
/* The kernel's own page tables: four levels of 4 KiB pages, walked by shared
 * code with each CPU's entry format (below). Only the kernel half of the
 * address space can be mapped, nothing is mapped for user programs, and nothing
 * is both writable and executable. Single core, callers keep interrupts off. */
#include <stdint.h>
#include <stdbool.h>
#include "parama/frames.h"

#define VM_PAGE UINT64_C(4096)
#define VM_BLOCK (UINT64_C(512) * VM_PAGE) /* one level 2 entry: 2 MiB */
/* What a mapping allows. With none of these it is read-only data. */
enum { VM_WRITE = 1u, VM_EXEC = 2u, VM_DEVICE = 4u, VM_FRAMEBUFFER = 8u };

typedef struct {
    uint64_t root;      /* physical address of the kernel's top table */
    uint64_t user_root; /* an empty table, for CPUs that keep the halves apart */
    frames_t *frames;
} vm_t;

bool vm_init(vm_t *vm, frames_t *frames);
/* Maps size bytes at virt to phys. Refuses unaligned, wrapping or user-half
 * ranges, write+execute, and anything that overlaps an existing mapping. A
 * refused or failed call maps nothing. */
bool vm_map(vm_t *vm, uint64_t virt, uint64_t phys, uint64_t size, unsigned flags);
/* Removes one 4 KiB page and tells the CPU to forget it. False if virt is not
 * mapped as a page of its own. */
bool vm_unmap(vm_t *vm, uint64_t virt);
/* The physical address and permissions behind virt, if it is mapped. */
bool vm_lookup(const vm_t *vm, uint64_t virt, uint64_t *phys, unsigned *flags);
/* One loaded part of the kernel, page aligned, and what may be done with it. */
typedef struct { uint64_t start, end; unsigned flags; } vm_segment_t;
/* Where the bootloader put the kernel, and how its parts are to be mapped. */
typedef struct {
    const vm_segment_t *segments;
    uint64_t segment_count;
    const uint64_t *guards; /* pages inside segments to leave unmapped, under stacks */
    uint64_t guard_count;
    uint64_t virt_base, phys_base; /* the same byte of the image, both ways */
    uint64_t hhdm_offset;
} vm_image_t;
/* Maps the segments where they run. Those that may not be written are also
 * mapped read-only in the direct map, so no alias of the code can be written:
 * call this before vm_map_memory. After a failure the tables are not to be used. */
bool vm_map_image(vm_t *vm, const vm_image_t *image);
/* Maps every memory map region the kernel reaches at offset + its physical
 * address: RAM and firmware tables as data, the screen's memory as such. Pages
 * that are already mapped there keep their permissions. */
bool vm_map_memory(vm_t *vm, const struct limine_memmap_response *map, uint64_t offset);

/* Each CPU's entry format (kernel/arch/<cpu>/paging.c). A level 2 entry may map
 * a whole 2 MiB block; every level 3 entry maps a page. */
uint64_t arch_kernel_base(void); /* the lowest address of the kernel's half */
uint64_t arch_pte_table(uint64_t phys);
uint64_t arch_pte_leaf(uint64_t phys, unsigned flags, bool block);
bool arch_pte_present(uint64_t entry);
bool arch_pte_is_block(uint64_t entry); /* for a present level 2 entry */
uint64_t arch_pte_address(uint64_t entry, bool block);
unsigned arch_pte_flags(uint64_t entry, bool block);
/* What the CPU must be told after the tables change. */
void arch_mapping_added(void);
void arch_mapping_removed(uint64_t virt);
#endif
