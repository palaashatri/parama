/* x86-64 page table entries. No instructions here: the host tests use it too. */
#include "parama/vm.h"
#define PRESENT (UINT64_C(1) << 0)
#define WRITABLE (UINT64_C(1) << 1)
#define PWT (UINT64_C(1) << 3)
#define PCD (UINT64_C(1) << 4)
#define ACCESSED (UINT64_C(1) << 5)
#define DIRTY (UINT64_C(1) << 6)
#define PAGE_PAT (UINT64_C(1) << 7)   /* in a last level entry */
#define BLOCK (UINT64_C(1) << 7)      /* in a level 2 entry */
#define BLOCK_PAT (UINT64_C(1) << 12) /* in a level 2 block entry */
#define NO_EXECUTE (UINT64_C(1) << 63)
#define PAGE_ADDRESS UINT64_C(0x000ffffffffff000)
#define BLOCK_ADDRESS UINT64_C(0x000fffffffe00000)

uint64_t arch_kernel_base(void) { return UINT64_C(0xffff800000000000); }
/* Tables allow everything; the leaf entries decide. */
uint64_t arch_pte_table(uint64_t phys) { return phys | PRESENT | WRITABLE; }

/* Caching is picked by an index into the PAT that Limine sets up: 0 is
 * write-back, 3 uncached, 5 write-combining. */
uint64_t arch_pte_leaf(uint64_t phys, unsigned flags, bool block) {
    uint64_t entry = phys | PRESENT | ACCESSED;
    if (flags & VM_WRITE) entry |= WRITABLE | DIRTY;
    if (!(flags & VM_EXEC)) entry |= NO_EXECUTE;
    if (block) entry |= BLOCK;
    if (flags & VM_DEVICE) entry |= PCD | PWT;
    if (flags & VM_FRAMEBUFFER) entry |= PWT | (block ? BLOCK_PAT : PAGE_PAT);
    return entry;
}
bool arch_pte_present(uint64_t entry) { return (entry & PRESENT) != 0; }
bool arch_pte_is_block(uint64_t entry) { return (entry & BLOCK) != 0; }
uint64_t arch_pte_address(uint64_t entry, bool block) { return entry & (block ? BLOCK_ADDRESS : PAGE_ADDRESS); }
unsigned arch_pte_flags(uint64_t entry, bool block) {
    unsigned flags = 0;
    if (entry & WRITABLE) flags |= VM_WRITE;
    if (!(entry & NO_EXECUTE)) flags |= VM_EXEC;
    unsigned pat = ((entry & (block ? BLOCK_PAT : PAGE_PAT)) ? 4u : 0u)
        | ((entry & PCD) ? 2u : 0u) | ((entry & PWT) ? 1u : 0u);
    if (pat == 3u) flags |= VM_DEVICE;
    if (pat == 5u) flags |= VM_FRAMEBUFFER;
    return flags;
}
