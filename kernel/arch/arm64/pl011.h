#ifndef PARAMA_ARM64_PL011_H
#define PARAMA_ARM64_PL011_H
#include <stdbool.h>
#include <stdint.h>
/* Register offsets, in bytes. */
enum { PL011_DR = 0x00, PL011_FR = 0x18, PL011_LCRH = 0x2c, PL011_CR = 0x30, PL011_IMSC = 0x38 };
/* Starts the port at base. write returns false if the write faulted; the port is
 * then no console and nothing more is written to it. */
bool pl011_start(uint64_t base, bool (*write)(uint64_t address, uint32_t value));
/* Sends one character, waiting a bounded time for room; a port that never has
 * any loses it. *stalled, false at first, remembers that, so that later bytes do
 * not wait again until there is room. False if the port faulted: it is then no
 * console. */
bool pl011_put(uint64_t base, char ch, bool (*read)(uint64_t address, uint32_t *value),
               bool (*write)(uint64_t address, uint32_t value), bool *stalled);
#endif
