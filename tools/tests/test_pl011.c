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
static unsigned reads, read_fails_at; /* the read that faults, counted from 1; 0 for none */
static uint32_t flags;                /* what the status register answers */
static bool fake_read(uint64_t address, uint32_t *value) {
    assert(address == 0x9000000 + 0x18);
    if (++reads == read_fails_at) return false;
    *value = reads < 3 ? 0x20 : flags; /* full for two looks */
    return true;
}
int main(void) {
    bool stalled = false;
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
    /* A character waits for room, then goes to the data register. */
    fail_at = writes = 0;
    assert(pl011_put(0x9000000, 'A', fake_read, fake_write, &stalled));
    assert(reads == 3 && writes == 1 && seen[0].address == 0x9000000 && seen[0].value == 'A');
    /* A status read or a data write that faults ends the console. */
    for (read_fails_at = 1; read_fails_at <= 3; ++read_fails_at) {
        reads = writes = 0;
        assert(!pl011_put(0x9000000, 'A', fake_read, fake_write, &stalled));
        assert(reads == read_fails_at && writes == 0);
    }
    read_fails_at = reads = writes = 0;
    fail_at = 1;
    assert(!pl011_put(0x9000000, 'A', fake_read, fake_write, &stalled));
    /* A port that never has room loses the character and is kept. */
    reads = writes = fail_at = 0;
    flags = 0x20;
    assert(pl011_put(0x9000000, 'A', fake_read, fake_write, &stalled));
    assert(reads == 1000000 && writes == 0);
    assert(stalled);
    /* The wait is not paid again for every later byte: a stalled port is looked at once. */
    reads = 3;
    assert(pl011_put(0x9000000, 'B', fake_read, fake_write, &stalled));
    assert(reads == 4 && writes == 0);
    /* Once it has room again it is used, and a new stall gets the full wait. */
    flags = 0;
    assert(pl011_put(0x9000000, 'C', fake_read, fake_write, &stalled));
    assert(!stalled && writes == 1 && seen[0].value == 'C');
    flags = 0x20;
    reads = 3;
    writes = 0;
    assert(pl011_put(0x9000000, 'D', fake_read, fake_write, &stalled));
    assert(reads == 3 + 1000000 && writes == 0);
    puts("[UNIT][PASS] pl011: a port that faults is refused");
    return 0;
}
