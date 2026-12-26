#include "parama/arch.h"
#include "parama/serial.h"
#include <stdint.h>
#include <stddef.h>
#define COM1 0x3f8u
static inline void outb(uint16_t port, uint8_t data) {
    __asm__ volatile ("outb %0, %1" :: "a"(data), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t result;
    __asm__ volatile ("inb %1, %0" : "=a"(result) : "Nd"(port));
    return result;
}
bool arch_console_init(const arch_boot_info_t *boot) {
    (void)boot; /* COM1 has a fixed address on PCs */
    outb(COM1 + 1, 0x00); /* disable UART interrupts */
    outb(COM1 + 3, 0x80); /* divisor latch access */
    outb(COM1 + 0, 0x01); /* baud divisor low: 115200 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03); /* 8N1 */
    outb(COM1 + 2, 0xc7); /* FIFO enabled, clear, 14-byte threshold */
    outb(COM1 + 4, 0x03); /* DTR and RTS */
    return true;
}
void arch_console_putc(char ch) {
    /* Bounded UART polling: never wedge the kernel if the port disappears. */
    for (uint32_t spins = 0; spins < 100000u; ++spins) {
        if ((inb(COM1 + 5) & 0x20u) != 0) {
            outb(COM1, (uint8_t)ch);
            return;
        }
    }
}
const char *arch_description(void) { return "x86-64"; }
uint64_t arch_page_size(void) { return 4096; }
void arch_halt(void) {
    for (;;) __asm__ volatile ("cli; hlt");
}
void arch_fault_test(void) {
    /* A canonical address that nothing maps: a page fault, not a protection fault. */
    __asm__ volatile ("movabsq $0x1111111111111111, %%r12\n\t"
                      "movabsq $0x2222222222222222, %%r13\n\t"
                      "movabsq $0x00005ead00000000, %%rax\n\t"
                      "movq (%%rax), %%rax" ::: "rax", "r12", "r13", "memory");
}

/* Control register and feature bits. */
#define CR0_WP (UINT64_C(1) << 16)
#define CR4_UMIP (UINT64_C(1) << 11)
#define CR4_LA57 (UINT64_C(1) << 12)
#define CR4_SMEP (UINT64_C(1) << 20)
#define CR4_SMAP (UINT64_C(1) << 21)
#define MSR_EFER 0xc0000080u
#define EFER_NXE (UINT64_C(1) << 11)

static uint64_t read_cr0(void) { uint64_t v; __asm__ volatile ("movq %%cr0, %0" : "=r"(v)); return v; }
static uint64_t read_cr4(void) { uint64_t v; __asm__ volatile ("movq %%cr4, %0" : "=r"(v)); return v; }
static void write_cr0(uint64_t v) { __asm__ volatile ("movq %0, %%cr0" :: "r"(v) : "memory"); }
static void write_cr4(uint64_t v) { __asm__ volatile ("movq %0, %%cr4" :: "r"(v) : "memory"); }
static uint64_t read_msr(uint32_t msr) {
    uint32_t low, high;
    __asm__ volatile ("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return (uint64_t)high << 32 | low;
}
static void write_msr(uint32_t msr, uint64_t v) {
    __asm__ volatile ("wrmsr" :: "c"(msr), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)) : "memory");
}
typedef struct { uint32_t a, b, c, d; } cpuid_t;
/* All zero for a leaf the CPU does not have. */
static cpuid_t cpuid(uint32_t leaf) {
    cpuid_t r;
    __asm__ volatile ("cpuid" : "=a"(r.a), "=b"(r.b), "=c"(r.c), "=d"(r.d) : "a"(leaf & 0x80000000u), "c"(0));
    if (r.a < leaf) return (cpuid_t){ 0, 0, 0, 0 };
    __asm__ volatile ("cpuid" : "=a"(r.a), "=b"(r.b), "=c"(r.c), "=d"(r.d) : "a"(leaf), "c"(0));
    return r;
}

const char *arch_paging_problem(void) {
    if (!(cpuid(0x80000001u).d & (1u << 20))) return "This CPU has no no-execute bit";
    if (read_cr4() & CR4_LA57) return "The bootloader turned on five level paging";
    return NULL;
}
bool arch_map_devices(vm_t *vm) {
    (void)vm; /* the serial port is reached through port numbers */
    return true;
}
void arch_activate(const vm_t *vm) {
    /* No-execute first: without it that bit in the new tables is an error. */
    write_msr(MSR_EFER, read_msr(MSR_EFER) | EFER_NXE);
    write_cr0(read_cr0() | CR0_WP);
    /* Changing CR4.PGE drops every cached translation, global ones too. */
    uint64_t cr4 = read_cr4();
    write_cr4(cr4 & ~(UINT64_C(1) << 7));
    __asm__ volatile ("movq %0, %%cr3" :: "r"(vm->root) : "memory");
    cpuid_t features = cpuid(7);
    if (features.b & (1u << 7)) cr4 |= CR4_SMEP;
    if (features.b & (1u << 20)) cr4 |= CR4_SMAP;
    if (features.c & (1u << 2)) cr4 |= CR4_UMIP;
    write_cr4(cr4);
    /* With SMAP, the flag that would let the kernel touch user memory is off. */
    if (cr4 & CR4_SMAP) __asm__ volatile ("clac");
}
static void report(const char *name, bool on) {
    serial_write(name);
    serial_write(on ? " on" : " missing");
}
void arch_report_protections(void) {
    uint64_t cr4 = read_cr4();
    serial_write("[cpu] Protections: ");
    report("NX", read_msr(MSR_EFER) & EFER_NXE);
    report(", WP", read_cr0() & CR0_WP);
    report(", SMEP", cr4 & CR4_SMEP);
    report(", SMAP", cr4 & CR4_SMAP);
    report(", UMIP", cr4 & CR4_UMIP);
    serial_write("\n");
}
void arch_mapping_added(void) {
    /* x86 does not remember that an address was unmapped. */
    __asm__ volatile ("" ::: "memory");
}
void arch_mapping_removed(uint64_t virt) {
    __asm__ volatile ("invlpg (%0)" :: "r"(virt) : "memory");
}
