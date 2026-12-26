/* Host tests for the device tree reader: hand-built trees, then many damaged
 * copies. Each blob lives in an exact-size allocation so AddressSanitizer
 * reports any read past its end. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parama/devicetree.h"
typedef struct { uint8_t s[2048]; uint32_t used; uint8_t names[512]; uint32_t names_used; } builder_t;
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static void word(builder_t *b, uint32_t v) { put32(b->s + b->used, v); b->used += 4; }
static void bytes(builder_t *b, const void *p, uint32_t n) {
    if (n) memcpy(b->s + b->used, p, n);
    b->used += n;
    while (b->used % 4) b->s[b->used++] = 0;
}
static void begin(builder_t *b, const char *name) { word(b, 1); bytes(b, name, (uint32_t)strlen(name) + 1); }
static void end(builder_t *b) { word(b, 2); }
static void prop(builder_t *b, const char *name, const void *value, uint32_t n) {
    word(b, 3); word(b, n); word(b, b->names_used);
    memcpy(b->names + b->names_used, name, strlen(name) + 1);
    b->names_used += (uint32_t)strlen(name) + 1;
    bytes(b, value, n);
}
static void text(builder_t *b, const char *name, const char *v) { prop(b, name, v, (uint32_t)strlen(v) + 1); }
static void cell(builder_t *b, const char *name, uint32_t v) { uint8_t c[4]; put32(c, v); prop(b, name, c, 4); }
static uint8_t *finish(builder_t *b, uint32_t *size) {
    word(b, 9);
    *size = 56 + b->used + b->names_used;
    uint8_t *blob = calloc(1, *size);
    assert(blob);
    put32(blob, 0xd00dfeed); put32(blob + 4, *size); put32(blob + 8, 56); put32(blob + 12, 56 + b->used);
    put32(blob + 16, 40); put32(blob + 20, 17); put32(blob + 24, 16);
    put32(blob + 32, b->names_used); put32(blob + 36, b->used);
    memcpy(blob + 56, b->s, b->used);
    memcpy(blob + 56 + b->used, b->names, b->names_used);
    return blob;
}
typedef struct { const char *stdout_path, *alias, *compatible; uint32_t compatible_size, address_cells, size_cells; bool nested; const char *status; uint32_t length; } shape_t;
static uint8_t *make(shape_t c, uint32_t *size) {
    static builder_t b;
    memset(&b, 0, sizeof b);
    begin(&b, "");
    if (c.address_cells) cell(&b, "#address-cells", c.address_cells);
    if (c.size_cells) cell(&b, "#size-cells", c.size_cells);
    word(&b, 4); /* a NOP is legal anywhere */
    begin(&b, "decoy"); begin(&b, "pl011@9000000"); text(&b, "compatible", "arm,pl011"); end(&b); end(&b);
    if (c.nested) begin(&b, "soc");
    begin(&b, "pl011@9000000");
    prop(&b, "compatible", c.compatible, c.compatible_size);
    uint8_t reg[16] = { 0 };
    uint32_t n = 0;
    if (c.address_cells != 1) { put32(reg, 0x12); n = 4; }
    put32(reg + n, 0x09000000); uint32_t length = c.length ? c.length : 0x1000;
    put32(reg + n + 4, c.size_cells == 2 ? 0 : length);
    if (c.size_cells == 2) put32(reg + n + 8, length);
    if (c.status) text(&b, "status", c.status);
    prop(&b, "reg", reg, n + 4 + 4 * (c.size_cells ? c.size_cells : 1));
    end(&b);
    if (c.nested) end(&b);
    if (c.alias) { begin(&b, "aliases"); text(&b, "serial0", c.alias); end(&b); }
    begin(&b, "chosen");
    if (c.stdout_path) text(&b, "stdout-path", c.stdout_path);
    end(&b);
    end(&b);
    return finish(&b, size);
}
static bool find(shape_t c, uint64_t *base) {
    uint32_t size;
    uint8_t *blob = make(c, &size);
    bool ok = devicetree_find_pl011(blob, base);
    free(blob);
    return ok;
}
#define PL011 "arm,pl011\0arm,primecell"
#define DIRECT { .stdout_path = "/pl011@9000000", .compatible = PL011, .compatible_size = sizeof PL011, .address_cells = 2, .size_cells = 2 }
int main(void) {
    uint64_t base = 0;
    shape_t c = DIRECT;
    assert(find(c, &base) && base == UINT64_C(0x1209000000));
    c.address_cells = 1; c.size_cells = 1;
    assert(find(c, &base) && base == 0x09000000);
    c.address_cells = 0; c.size_cells = 0; /* the specification's defaults: 2 and 1 */
    assert(find(c, &base) && base == UINT64_C(0x1209000000));
    c = (shape_t)DIRECT;
    c.stdout_path = "/pl011@9000000:115200n8";
    assert(find(c, &base));
    c.stdout_path = "serial0:115200n8"; c.alias = "/pl011@9000000";
    assert(find(c, &base));
    c.status = "okay"; c.length = 0x3c;
    assert(find(c, &base));

    base = 7;
    c = (shape_t)DIRECT; c.stdout_path = "serial0:115200n8";
    c.alias = "pl011@9000000"; assert(!find(c, &base));            /* alias must be a full path */
    c.alias = NULL; assert(!find(c, &base));                       /* alias missing */
    c.stdout_path = NULL; assert(!find(c, &base));                 /* no console chosen */
    c.stdout_path = ""; assert(!find(c, &base));
    c.stdout_path = "/"; assert(!find(c, &base));
    c.stdout_path = "/pl011@900000"; assert(!find(c, &base));      /* no partial names */
    c = (shape_t)DIRECT; c.compatible = "ns16550a"; c.compatible_size = 9; assert(!find(c, &base));
    c = (shape_t)DIRECT; c.compatible_size = 9; assert(!find(c, &base)); /* unterminated text */
    c = (shape_t)DIRECT; c.address_cells = 3; assert(!find(c, &base));
    c = (shape_t)DIRECT; c.nested = true; assert(!find(c, &base)); /* not directly under the root */
    c = (shape_t)DIRECT; c.status = "disabled"; assert(!find(c, &base));
    c.status = ""; assert(!find(c, &base));
    c = (shape_t)DIRECT; c.length = 0x3b; assert(!find(c, &base)); /* too small for the registers */
    c.address_cells = 1; c.size_cells = 1; assert(!find(c, &base));
    assert(!devicetree_find_pl011(NULL, &base));
    assert(base == 7);

    uint32_t size;
    uint8_t *good = make((shape_t)DIRECT, &size);
    assert(!devicetree_find_pl011(good, NULL));
    for (uint32_t cut = 40; cut < size; ++cut) { /* a shorter tree that says so */
        uint8_t *blob = malloc(cut);
        memcpy(blob, good, cut); put32(blob + 4, cut);
        assert(!devicetree_find_pl011(blob, &base));
        free(blob);
    }
    uint32_t seed = 2026, found = 0;
    for (int round = 0; round < 300000; ++round) {
        uint8_t *blob = malloc(size);
        memcpy(blob, good, size);
        for (uint32_t n = 1 + (uint32_t)round % 4; n; --n) {
            seed = seed * 1664525u + 1013904223u;
            uint32_t at = (seed >> 8) % size;
            if (at >= 4 && at < 8) continue; /* the allocation must match the stated size */
            blob[at] = (seed & 1) ? (uint8_t)(seed >> 24) : (uint8_t)(blob[at] ^ (1u << ((seed >> 1) & 7u)));
        }
        found += devicetree_find_pl011(blob, &base);
        free(blob);
    }
    assert(found > 0 && found < 300000); /* the damage must matter sometimes, not always */
    free(good);
    puts("[UNIT][PASS] devicetree: console lookup, truncation and 300000 damaged trees");
    return 0;
}
