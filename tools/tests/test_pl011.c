#include "pl011.h"
#include <assert.h>
#include <stdio.h>

static struct { uint64_t address; uint32_t value; } seen[8];
static unsigned writes, fail_at; /* the write that faults, counted from 1; 0 for none */
static bool fake_write(uint64_t address, uint32_t value) {
    assert(writes < 8);
    seen[writes].address = address;
    seen[writes].value = value;
    return ++writes != fail_at;
}
int main(void) {
    static const struct { uint32_t offset, value; } expected[] = {
        { 0x30, 0 }, { 0x38, 0 }, { 0x2c, 0x70 }, { 0x30, 0x301 } };
    assert(pl011_start(0x9000000, fake_write));
    assert(writes == 4);
    for (unsigned i = 0; i < 4; ++i)
        assert(seen[i].address == 0x9000000 + expected[i].offset && seen[i].value == expected[i].value);
    /* A port that faults on any write is no console, and is left alone after. */
    for (fail_at = 1; fail_at <= 4; ++fail_at) {
        writes = 0;
        assert(!pl011_start(0x9000000, fake_write));
        assert(writes == fail_at);
    }
    puts("[UNIT][PASS] pl011: a port that faults when written is refused");
    return 0;
}
