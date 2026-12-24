/* ARM64 page table entries, 4 KiB granule. No instructions here: the host tests
 * use it too. */
#include "parama/vm.h"
#define VALID (UINT64_C(1) << 0)
#define PAGE_OR_TABLE (UINT64_C(1) << 1) /* clear in a level 2 block */
#define READ_ONLY (UINT64_C(1) << 7)
#define INNER_SHAREABLE (UINT64_C(3) << 8)
#define ACCESSED (UINT64_C(1) << 10)
#define PXN (UINT64_C(1) << 53) /* the kernel may not execute it */
#define UXN (UINT64_C(1) << 54) /* user programs may not execute it */
#define PAGE_ADDRESS UINT64_C(0x0000fffffffff000)
#define BLOCK_ADDRESS UINT64_C(0x0000ffffffe00000)
/* Indexes into MAIR_EL1. Limine fixes 0 as normal memory and 1 as what the
 * screen needs; the kernel sets 7 to device memory. */
enum { ATTRIBUTE_NORMAL = 0, ATTRIBUTE_SCREEN = 1, ATTRIBUTE_DEVICE = 7 };

uint64_t arch_kernel_base(void) { return UINT64_C(0xffff000000000000); }
uint64_t arch_pte_table(uint64_t phys) { return phys | VALID | PAGE_OR_TABLE; }

uint64_t arch_pte_leaf(uint64_t phys, unsigned flags, bool block) {
    unsigned attribute = (flags & VM_DEVICE) ? ATTRIBUTE_DEVICE
        : (flags & VM_FRAMEBUFFER) ? ATTRIBUTE_SCREEN : ATTRIBUTE_NORMAL;
    uint64_t entry = phys | VALID | ACCESSED | UXN | INNER_SHAREABLE | (uint64_t)attribute << 2;
    if (!block) entry |= PAGE_OR_TABLE;
    if (!(flags & VM_WRITE)) entry |= READ_ONLY;
    if (!(flags & VM_EXEC)) entry |= PXN;
    return entry;
}
bool arch_pte_present(uint64_t entry) { return (entry & VALID) != 0; }
bool arch_pte_is_block(uint64_t entry) { return (entry & PAGE_OR_TABLE) == 0; }
uint64_t arch_pte_address(uint64_t entry, bool block) { return entry & (block ? BLOCK_ADDRESS : PAGE_ADDRESS); }
unsigned arch_pte_flags(uint64_t entry, bool block) {
    (void)block;
    unsigned flags = 0;
    if (!(entry & READ_ONLY)) flags |= VM_WRITE;
    if (!(entry & PXN)) flags |= VM_EXEC;
    unsigned attribute = (unsigned)(entry >> 2) & 7u;
    if (attribute == ATTRIBUTE_DEVICE) flags |= VM_DEVICE;
    if (attribute == ATTRIBUTE_SCREEN) flags |= VM_FRAMEBUFFER;
    return flags;
}
