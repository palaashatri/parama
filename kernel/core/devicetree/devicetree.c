/* Minimal reader for the flattened device tree format (Devicetree
 * Specification v0.4, chapter 5). It answers one boot question and is not a
 * general device tree library. Every read is bounds-checked. */
#include "parama/devicetree.h"
#include <stddef.h>
#define FDT_MAGIC 0xd00dfeedu
#define PL011_REGISTERS 0x3cu /* bytes the console driver touches */
#define FDT_MAX_SIZE (8u * 1024u * 1024u)
enum { FDT_BEGIN_NODE = 1, FDT_END_NODE = 2, FDT_PROP = 3, FDT_NOP = 4, FDT_END = 9 };
typedef struct { const uint8_t *p; uint32_t size; } span_t;
typedef struct { span_t structure, strings; } tree_t;
typedef struct { uint32_t offset; uint32_t token; span_t name; span_t value; } item_t;

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
/* Text up to its terminator; fails if there is none inside the span. */
static bool text_at(span_t s, uint32_t offset, span_t *out) {
    for (uint32_t i = offset; i < s.size; ++i) {
        if (s.p[i] == 0) { *out = (span_t){ s.p + offset, i - offset }; return true; }
    }
    return false;
}
static bool same(span_t a, const char *b) {
    uint32_t i = 0;
    for (; i < a.size; ++i) if (b[i] == 0 || a.p[i] != (uint8_t)b[i]) return false;
    return b[i] == 0;
}
static bool same_span(span_t a, span_t b) {
    if (a.size != b.size) return false;
    for (uint32_t i = 0; i < a.size; ++i) if (a.p[i] != b.p[i]) return false;
    return true;
}
static bool open_tree(const void *blob, tree_t *t) {
    const uint8_t *b = blob;
    if (b == NULL || ((uintptr_t)b & 7u) != 0 || be32(b) != FDT_MAGIC) return false;
    uint32_t total = be32(b + 4), structure = be32(b + 8), strings = be32(b + 12);
    uint32_t last_compatible = be32(b + 24), strings_size = be32(b + 32), structure_size = be32(b + 36);
    if (total < 40 || total > FDT_MAX_SIZE || last_compatible > 17) return false;
    if ((structure & 3u) != 0 || structure < 40 || structure > total || structure_size > total - structure) return false;
    if (strings < 40 || strings > total || strings_size > total - strings) return false;
    *t = (tree_t){ { b + structure, structure_size }, { b + strings, strings_size } };
    return true;
}
/* Reads the item at it->offset and moves the offset past it. */
static bool next_item(const tree_t *t, item_t *it) {
    span_t s = t->structure;
    for (;;) {
        if (it->offset > s.size || s.size - it->offset < 4) return false;
        it->token = be32(s.p + it->offset);
        it->offset += 4;
        if (it->token != FDT_NOP) break;
    }
    uint32_t used;
    if (it->token == FDT_BEGIN_NODE) {
        if (!text_at(s, it->offset, &it->name)) return false;
        used = it->name.size + 1;
    } else if (it->token == FDT_PROP) {
        if (s.size - it->offset < 8) return false;
        uint32_t length = be32(s.p + it->offset), name = be32(s.p + it->offset + 4);
        it->offset += 8;
        if (length > s.size - it->offset || !text_at(t->strings, name, &it->name)) return false;
        it->value = (span_t){ s.p + it->offset, length };
        used = length;
    } else {
        return it->token == FDT_END_NODE; /* FDT_END and unknown tokens stop the walk */
    }
    uint32_t padded = (used + 3u) & ~3u; /* sizes are capped, so this cannot wrap */
    if (padded > s.size - it->offset) return false;
    it->offset += padded;
    return true;
}
/* Offset of the first item inside the root node. */
static bool enter_root(const tree_t *t, uint32_t *inside) {
    item_t it = { 0 };
    if (!next_item(t, &it) || it.token != FDT_BEGIN_NODE || it.name.size != 0) return false;
    *inside = it.offset;
    return true;
}
/* Finds a direct child of the root by its full name. */
static bool find_child(const tree_t *t, uint32_t root, span_t name, uint32_t *inside) {
    item_t it = { .offset = root };
    uint32_t depth = 0;
    while (next_item(t, &it)) {
        if (it.token == FDT_BEGIN_NODE) {
            if (depth == 0 && same_span(it.name, name)) { *inside = it.offset; return true; }
            ++depth;
        } else if (it.token == FDT_END_NODE) {
            if (depth == 0) return false;
            --depth;
        }
    }
    return false;
}
/* Properties come before child nodes, so the search ends at the first node. */
static bool find_property(const tree_t *t, uint32_t inside, span_t name, span_t *value) {
    item_t it = { .offset = inside };
    while (next_item(t, &it) && it.token == FDT_PROP) {
        if (same_span(it.name, name)) { *value = it.value; return true; }
    }
    return false;
}
#define NAME(text) ((span_t){ (const uint8_t *)(text), sizeof(text) - 1 })
static uint32_t cells(const tree_t *t, uint32_t root, span_t name, uint32_t fallback) {
    span_t v;
    if (!find_property(t, root, name, &v)) return fallback;
    return v.size == 4 ? be32(v.p) : 0;
}
bool devicetree_find_pl011(const void *blob, uint64_t *base) {
    tree_t t;
    uint32_t root, node;
    span_t value, path;
    if (base == NULL || !open_tree(blob, &t) || !enter_root(&t, &root)) return false;
    if (!find_child(&t, root, NAME("chosen"), &node)) return false;
    if (!find_property(&t, node, NAME("stdout-path"), &value) || !text_at(value, 0, &path)) return false;
    /* "/pl011@9000000" or "serial0:115200n8"; options follow the colon. */
    for (uint32_t i = 0; i < path.size; ++i) if (path.p[i] == ':') { path.size = i; break; }
    if (path.size == 0) return false;
    if (path.p[0] != '/') { /* an alias */
        if (!find_child(&t, root, NAME("aliases"), &node)) return false;
        if (!find_property(&t, node, path, &value) || !text_at(value, 0, &path)) return false;
        if (path.size == 0 || path.p[0] != '/') return false;
    }
    path = (span_t){ path.p + 1, path.size - 1 };
    if (!find_child(&t, root, path, &node)) return false; /* nested buses are not supported */
    if (!find_property(&t, node, NAME("compatible"), &value)) return false;
    bool is_pl011 = false;
    for (uint32_t i = 0; i < value.size;) {
        span_t entry;
        if (!text_at(value, i, &entry)) return false;
        if (same(entry, "arm,pl011")) is_pl011 = true;
        i += entry.size + 1;
    }
    uint32_t address_cells = cells(&t, root, NAME("#address-cells"), 2);
    uint32_t size_cells = cells(&t, root, NAME("#size-cells"), 1);
    if (!is_pl011 || address_cells < 1 || address_cells > 2 || size_cells < 1 || size_cells > 2) return false;
    /* No status means enabled; anything but "okay" means leave it alone. */
    if (find_property(&t, node, NAME("status"), &value)
        && (!text_at(value, 0, &path) || !(same(path, "okay") || same(path, "ok")))) return false;
    if (!find_property(&t, node, NAME("reg"), &value) || value.size < 4 * (address_cells + size_cells)) return false;
    const uint8_t *length = value.p + 4 * address_cells;
    bool large = size_cells == 2 && be32(length) != 0;
    if (!large && be32(length + 4 * (size_cells - 1)) < PL011_REGISTERS) return false;
    *base = address_cells == 2 ? (uint64_t)be32(value.p) << 32 | be32(value.p + 4) : be32(value.p);
    return true;
}
