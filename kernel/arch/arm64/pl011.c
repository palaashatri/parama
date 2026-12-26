#include "pl011.h"

bool pl011_start(uint64_t base, bool (*write)(uint64_t address, uint32_t value)) {
    return write(base + PL011_CR, 0)
        && write(base + PL011_IMSC, 0)      /* no interrupts */
        && write(base + PL011_LCRH, 0x70)   /* 8N1, FIFO on; keep the firmware's speed */
        && write(base + PL011_CR, 0x301);   /* enable, transmit, receive */
}
