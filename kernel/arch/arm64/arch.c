#include "parama/arch.h"
#include "parama/devicetree.h"
#include "parama/serial.h"
#include <stddef.h>
#include <stdint.h>
/* As entry.S lays it out on the fault stack. */
typedef struct { uint64_t x[31], sp, esr, far, elr, spsr; } arm64_frame_t;
_Static_assert(sizeof(arm64_frame_t) == 288, "entry.S saves 288 bytes");
void arm64_fault(uint64_t slot, const arm64_frame_t *frame);
bool arm64_can_read32(uint64_t address); /* entry.S */

static inline uint64_t read_tcr_el1(void) { uint64_t v; __asm__ volatile ("mrs %0, tcr_el1" : "=r"(v)); return v; }
static inline uint64_t read_mair_el1(void) { uint64_t v; __asm__ volatile ("mrs %0, mair_el1" : "=r"(v)); return v; }
static inline uint64_t read_current_el(void) { uint64_t v; __asm__ volatile ("mrs %0, CurrentEL" : "=r"(v)); return v; }

/* PL011 registers, as 32-bit word indexes. */
enum { UART_DR = 0x00 / 4, UART_FR = 0x18 / 4, UART_LCRH = 0x2c / 4, UART_CR = 0x30 / 4, UART_IMSC = 0x38 / 4 };
static volatile uint32_t *uart; /* null until a console is mapped */
static uint64_t uart_phys;
/* Where the kernel's own tables put devices: above the kernel image. */
#define DEVICE_WINDOW UINT64_C(0xffffffffc0000000)

/* Maps one 4 KiB device page at its own physical address in the lower half,
 * which Limine leaves unused. The bootloader maps RAM but not devices. This
 * lasts only until the kernel moves onto its own tables. */
static bool map_device_page(const arch_boot_info_t *boot, uint64_t phys) {
    if (boot->frames == NULL || (phys & 4095u) != 0 || phys >= (UINT64_C(1) << 48)) return false;
    uint64_t tcr = read_tcr_el1();
    if ((tcr & 0x3fu) != 16u || ((tcr >> 14) & 3u) != 0) return false; /* not 4 levels of 4 KiB tables */
    /* The console is optional and startup is not: leave it the frame it needs. */
    if (boot->frames->free_pages < 4 + ARCH_BOOT_FRAMES_RESERVED) return false;
    volatile uint64_t *table[4];
    uint64_t table_phys[4];
    for (int level = 0; level < 4; ++level) {
        if (!boot_alloc_frame(boot->frames, &table_phys[level])) return false;
        if (table_phys[level] > UINT64_MAX - boot->hhdm_offset) return false;
        table[level] = (volatile uint64_t *)(uintptr_t)(table_phys[level] + boot->hhdm_offset);
        for (size_t i = 0; i < 512; ++i) table[level][i] = 0;
    }
    for (int level = 0; level < 3; ++level)
        table[level][(phys >> (39 - 9 * level)) & 511u] = table_phys[level + 1] | 3u;
    /* Page, attribute 7, accessed, privileged read/write, never executable. */
    table[3][(phys >> 12) & 511u] = phys | (UINT64_C(3) << 53) | (1u << 10) | (7u << 2) | 3u;
    /* Attribute 7 = Device-nGnRnE. Limine guarantees only 0 and 1 are used. */
    uint64_t mair = read_mair_el1() & ~(UINT64_C(0xff) << 56);
    __asm__ volatile ("dsb ishst\n msr mair_el1, %0\n msr ttbr0_el1, %1\n isb\n"
                      "tlbi vmalle1\n dsb ish\n isb" :: "r"(mair), "r"(table_phys[0]) : "memory");
    return true;
}
bool arch_console_init(const arch_boot_info_t *boot) {
    uint64_t base = 0;
    if (!boot || !devicetree_find_pl011(boot->device_tree, &base)) return false;
    if ((base & 3u) != 0 || (base & 4095u) > 4096u - 0x3cu) return false;
    if (!map_device_page(boot, base & ~UINT64_C(4095))) return false;
#ifdef PARAMA_FAULT_TEST
    /* Prove that a failed read comes back: if not, this build prints nothing. */
    if (arm64_can_read32(UINT64_C(0x0000dead00000000))) return false;
#endif
    volatile uint32_t *port = (volatile uint32_t *)(uintptr_t)base;
    if (!arm64_can_read32(base + UART_FR * 4)) return false; /* named, but not reachable */
    port[UART_CR] = 0;
    port[UART_IMSC] = 0;       /* no interrupts */
    port[UART_LCRH] = 0x70;    /* 8N1, FIFO on; keep the firmware's speed */
    port[UART_CR] = 0x301;     /* enable, transmit, receive */
    uart = port;
    uart_phys = base;
    return true;
}
void arch_console_putc(char ch) {
    if (uart == NULL) return;
    /* Bounded polling: never wedge the kernel if the port stops responding. */
    for (uint32_t spins = 0; spins < 1000000u; ++spins) {
        if ((uart[UART_FR] & 0x20u) == 0) {
            uart[UART_DR] = (uint8_t)ch;
            return;
        }
    }
}
const char *arch_description(void) {
    return ((read_current_el() >> 2) & 3u) == 2 ? "ARM64, EL2" : "ARM64, EL1";
}
void arch_halt(void) {
    __asm__ volatile ("msr daifset, #15");
    for (;;) __asm__ volatile ("wfi");
}
void arch_traps_init(void) { /* _start installed the vectors before any C ran */ }
uint64_t arch_page_size(void) {
    /* TG1 is the granule of the kernel's half of the address space. */
    switch ((read_tcr_el1() >> 30) & 3u) {
        case 1: return 16384;
        case 3: return 65536;
        default: return 4096;
    }
}
void arch_fault_test(void) {
    __asm__ volatile ("mov x20, #0x1111111111111111\n\t"
                      "mov x21, #0x2222222222222222\n\t"
                      "mov x0, #0x00005ead00000000\n\t"
                      "ldr x0, [x0]" ::: "x0", "x20", "x21", "memory");
}
__attribute__((noreturn)) void arm64_fault(uint64_t slot, const arm64_frame_t *frame) {
    static bool reporting;
    if (reporting) arch_halt(); /* the report itself faulted */
    reporting = true;
    static const char *const kinds[4] = { "synchronous", "IRQ", "FIQ", "SError" };
    serial_write("[kernel][FATAL] CPU fault: "); serial_write(kinds[slot & 3u]);
    serial_write(", vector "); serial_dec64(slot);
    serial_write("\n[kernel] ESR "); serial_hex64(frame->esr);
    serial_write(" FAR "); serial_hex64(frame->far);
    serial_write(" ELR "); serial_hex64(frame->elr);
    serial_write("\n[kernel]"); serial_register("SP", frame->sp); serial_register("SPSR", frame->spsr);
    for (unsigned i = 0; i < 31; ++i) {
        const char name[4] = { 'X', (char)('0' + i / 10), (char)('0' + i % 10), '\0' };
        if (i % 4 == 0) serial_write("\n[kernel]");
        serial_register(name, frame->x[i]);
    }
    serial_line("\n[kernel] Fault report complete");
    arch_halt();
}

void arm64_switch_ttbr1(uint64_t new_table, uint64_t empty_table); /* entry.S */

const char *arch_paging_problem(void) {
    uint64_t tcr = read_tcr_el1();
    bool lower = (tcr & 0x3fu) == 16u && ((tcr >> 14) & 3u) == 0 && !(tcr & (1u << 7));
    bool upper = ((tcr >> 16) & 0x3fu) == 16u && ((tcr >> 30) & 3u) == 2 && !(tcr & (1u << 23));
    return lower && upper ? NULL : "The bootloader did not set up 48-bit addresses with 4 KiB pages";
}
bool arch_map_devices(vm_t *vm) {
    if (uart == NULL) return true;
    return vm_map(vm, DEVICE_WINDOW, uart_phys & ~UINT64_C(4095), VM_PAGE, VM_WRITE | VM_DEVICE);
}
static void use_lower_table(uint64_t table) {
    __asm__ volatile ("dsb ishst\n msr ttbr0_el1, %0\n isb\n tlbi vmalle1\n dsb nsh\n isb"
                      :: "r"(table) : "memory");
}
/* Turns on write-means-never-execute and, if the CPU has it, the block on the
 * kernel using user memory by accident. */
static void protect(void) {
    uint64_t sctlr, features;
    __asm__ volatile ("mrs %0, sctlr_el1" : "=r"(sctlr));
    __asm__ volatile ("mrs %0, id_aa64mmfr1_el1" : "=r"(features));
    bool pan = ((features >> 20) & 0xfu) != 0;
    sctlr |= UINT64_C(1) << 19; /* WXN */
    if (pan) sctlr &= ~(UINT64_C(1) << 23); /* SPAN: an exception sets PAN */
    __asm__ volatile ("msr sctlr_el1, %0\n isb\n tlbi vmalle1\n dsb nsh\n isb" :: "r"(sctlr) : "memory");
    if (pan) __asm__ volatile (".arch_extension pan\n msr pan, #1");
}
void arch_activate(const vm_t *vm) {
    /* The switching code runs at its physical address while the kernel half
     * changes, so map that one page at itself in a table of its own. */
    uint64_t at = 0, table[4];
    unsigned flags = 0;
    if (!vm_lookup(vm, (uint64_t)(uintptr_t)arm64_switch_ttbr1, &at, &flags)) arch_halt();
    for (unsigned level = 0; level < 4; ++level)
        if (!frames_alloc(vm->frames, &table[level])) arch_halt();
    for (unsigned level = 0; level < 4; ++level) {
        uint64_t *entries = (uint64_t *)(uintptr_t)(table[level] + vm->frames->hhdm_offset);
        unsigned slot = (unsigned)(at >> (39 - 9 * level)) & 511u;
        entries[slot] = level < 3 ? arch_pte_table(table[level + 1])
                                  : arch_pte_leaf(at & ~UINT64_C(4095), VM_EXEC, false);
    }
    use_lower_table(table[0]);
    ((void (*)(uint64_t, uint64_t))(uintptr_t)at)(vm->root, vm->user_root);
    use_lower_table(vm->user_root);
    if (uart != NULL) uart = (volatile uint32_t *)(uintptr_t)(DEVICE_WINDOW + (uart_phys & 4095u));
    for (unsigned level = 0; level < 4; ++level) frames_free(vm->frames, table[level]);
    protect();
}
void arch_report_protections(void) {
    uint64_t sctlr, features, pan = 0;
    __asm__ volatile ("mrs %0, sctlr_el1" : "=r"(sctlr));
    __asm__ volatile ("mrs %0, id_aa64mmfr1_el1" : "=r"(features));
    if ((features >> 20) & 0xfu) __asm__ volatile (".arch_extension pan\n mrs %0, pan" : "=r"(pan));
    /* PXN and UXN are part of every page table entry this kernel writes. */
    serial_write("[cpu] Protections: PXN on, UXN on, WXN ");
    serial_write(sctlr & (UINT64_C(1) << 19) ? "on" : "missing");
    serial_write(", PAN ");
    serial_line(pan & (UINT64_C(1) << 22) ? "on" : "missing");
}
void arch_mapping_added(void) {
    __asm__ volatile ("dsb ishst\n isb" ::: "memory");
}
void arch_mapping_removed(uint64_t virt) {
    uint64_t page = (virt >> 12) & UINT64_C(0xfffffffffff);
    __asm__ volatile ("dsb ishst\n tlbi vaae1is, %0\n dsb ish\n isb" :: "r"(page) : "memory");
}
