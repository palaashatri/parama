#include "parama/start/grid.hpp"
#include <algorithm>
namespace parama::start {
namespace {
bool overlap(const Placement& a, const Placement& b) {
    const Cells ca = cells(a.size), cb = cells(b.size);
    return a.column < b.column + cb.w && b.column < a.column + ca.w && a.row < b.row + cb.h && b.row < a.row + ca.h;
}
bool above(const Placement& a, const Placement& b) { return a.row != b.row ? a.row < b.row : a.column < b.column; }
} // namespace
const Placement* Grid::find(int id) const {
    const auto it = std::ranges::find(tiles_, id, &Placement::id);
    return it == tiles_.end() ? nullptr : &*it;
}
int Grid::rows() const {
    int rows = 0;
    for (const Placement& t : tiles_) rows = std::max(rows, t.row + cells(t.size).h);
    return rows;
}
void Grid::add(int id, Size size) {
    if (find(id)) return;
    Placement p{id, size, 0, 0};
    for (;; ++p.row)
        for (p.column = 0; p.column + cells(size).w <= kColumns; ++p.column)
            if (std::ranges::none_of(tiles_, [&](const Placement& t) { return overlap(p, t); })) {
                tiles_.push_back(p);
                std::ranges::sort(tiles_, above);
                return;
            }
}
void Grid::remove(int id) {
    std::erase_if(tiles_, [id](const Placement& t) { return t.id == id; });
    settle(-1);
}
void Grid::move(int id, int column, int row) {
    const auto it = std::ranges::find(tiles_, id, &Placement::id);
    if (it == tiles_.end()) return;
    it->column = std::clamp(column, 0, kColumns - cells(it->size).w);
    it->row = std::clamp(row, 0, rows());
    settle(id);
}
void Grid::resize(int id, Size size) {
    const auto it = std::ranges::find(tiles_, id, &Placement::id);
    if (it == tiles_.end()) return;
    it->size = size;
    it->column = std::min(it->column, kColumns - cells(size).w);
    settle(id);
}
void Grid::settle(int fixed) {
    std::ranges::sort(tiles_, above);
    std::vector<Placement> placed;
    if (const Placement* f = find(fixed)) placed.push_back(*f);
    for (Placement t : tiles_) {
        if (t.id == fixed) continue;
        while (std::ranges::any_of(placed, [&](const Placement& p) { return overlap(t, p); })) ++t.row;
        placed.push_back(t);
    }
    std::ranges::sort(placed, above);
    // Close up rows that nothing occupies.
    int next_free = 0, shift = 0;
    for (Placement& t : placed) {
        shift += std::max(0, t.row - shift - next_free);
        t.row -= shift;
        next_free = std::max(next_free, t.row + cells(t.size).h);
    }
    tiles_ = std::move(placed);
}
} // namespace parama::start
