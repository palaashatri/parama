#include "pl011.h"

bool pl011_start(uint64_t base, bool (*write)(uint64_t address, uint32_t value)) {
    return write(base + PL011_CR, 0)
        && write(base + PL011_IMSC, 0)      /* no interrupts */
        && write(base + PL011_LCRH, 0x70)   /* 8N1, FIFO on; keep the firmware's speed */
        && write(base + PL011_CR, 0x301);   /* enable, transmit, receive */
}

bool pl011_put(uint64_t base, char ch, bool (*read)(uint64_t address, uint32_t *value),
               bool (*write)(uint64_t address, uint32_t value)) {
    /* Bounded polling: never wedge the kernel if the port stops responding. */
    for (uint32_t spins = 0; spins < 1000000u; ++spins) {
        uint32_t flags;
        if (!read(base + PL011_FR, &flags)) return false;
        if ((flags & 0x20u) == 0) return write(base + PL011_DR, (uint8_t)ch);
    }
    return true;
}
