#include "parama/arch.h"
#include "parama/devicetree.h"
#include "parama/serial.h"
#include <stddef.h>
#include <stdint.h>
void arm64_fault(uint64_t esr, uint64_t far, uint64_t elr, uint64_t slot);
bool arm64_can_read32(uint64_t address); /* entry.S */

static inline uint64_t read_tcr_el1(void) { uint64_t v; __asm__ volatile ("mrs %0, tcr_el1" : "=r"(v)); return v; }
static inline uint64_t read_mair_el1(void) { uint64_t v; __asm__ volatile ("mrs %0, mair_el1" : "=r"(v)); return v; }
static inline uint64_t read_current_el(void) { uint64_t v; __asm__ volatile ("mrs %0, CurrentEL" : "=r"(v)); return v; }

/* PL011 registers, as 32-bit word indexes. */
enum { UART_DR = 0x00 / 4, UART_FR = 0x18 / 4, UART_LCRH = 0x2c / 4, UART_CR = 0x30 / 4, UART_IMSC = 0x38 / 4 };
static volatile uint32_t *uart; /* null until a console is mapped */

/* Maps one 4 KiB device page at its own physical address in the lower half,
 * which Limine leaves unused. The bootloader maps RAM but not devices. This
 * is boot-only scaffolding: M2's memory manager replaces it. */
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
bool arch_faults_reported(void) { return true; }
__attribute__((noreturn)) void arm64_fault(uint64_t esr, uint64_t far, uint64_t elr, uint64_t slot) {
    static bool reporting;
    if (reporting) arch_halt(); /* the report itself faulted */
    reporting = true;
    static const char *const kinds[4] = { "synchronous", "IRQ", "FIQ", "SError" };
    serial_write("[kernel][FATAL] CPU fault: "); serial_write(kinds[slot & 3u]);
    serial_write(", vector "); serial_dec64(slot);
    serial_write("\n[kernel] ESR "); serial_hex64(esr);
    serial_write(" FAR "); serial_hex64(far);
    serial_write(" ELR "); serial_hex64(elr); serial_write("\n");
    arch_halt();
}
