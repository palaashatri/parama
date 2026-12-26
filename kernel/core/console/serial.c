#include "parama/serial.h"
#include "parama/arch.h"
#include <stdint.h>
/* Text formatting shared by every CPU; the port itself is arch code. */
void serial_putc(char ch) { arch_console_putc(ch); }
void serial_write(const char *text) {
    if (text == 0) return;
    for (; *text; ++text) {
        if (*text == '\n') serial_putc('\r');
        serial_putc(*text);
    }
}
void serial_line(const char *text) { serial_write(text); serial_write("\n"); }
void serial_hex64(uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    serial_write("0x");
    for (int i = 15; i >= 0; --i) serial_putc(digits[(value >> (i * 4)) & 15u]);
}
void serial_register(const char *name, uint64_t value) {
    serial_write(" "); serial_write(name); serial_write(" "); serial_hex64(value);
}
void serial_dec64(uint64_t value) {
    char buf[20];
    unsigned used = 0;
    do { buf[used++] = (char)('0' + (value % 10u)); value /= 10u; } while (value != 0);
    while (used) serial_putc(buf[--used]);
}
