#include "parama/arch.h"
#include <stdint.h>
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
void arch_halt(void) {
    for (;;) __asm__ volatile ("cli; hlt");
}
bool arch_faults_reported(void) { return false; /* needs the IDT: M2 */ }
