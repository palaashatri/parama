// Where tiles sit. Pure arithmetic: no drawing, no time.
#pragma once
#include <vector>
namespace parama::start {
inline constexpr int kColumns = 4;
enum class Size { small, medium, wide, large };
struct Cells { int w, h; };
constexpr Cells cells(Size s) {
    switch (s) {
    case Size::small: return {1, 1};
    case Size::medium: return {2, 2};
    case Size::wide: return {4, 2};
    case Size::large: return {4, 4};
    }
    return {1, 1};
}
// The order the resize button goes through.
constexpr Size next_size(Size s) {
    switch (s) {
    case Size::small: return Size::large;
    case Size::large: return Size::wide;
    case Size::wide: return Size::medium;
    case Size::medium: return Size::small;
    }
    return Size::small;
}
struct Placement {
    int id = 0;
    Size size = Size::medium;
    int column = 0, row = 0;
    friend bool operator==(const Placement&, const Placement&) = default;
};
// Always true of a grid: tiles are inside the columns, never overlap, and no
// completely empty row lies above a tile.
class Grid {
public:
    const std::vector<Placement>& tiles() const { return tiles_; }
    const Placement* find(int id) const;
    int rows() const;
    // Adds a tile in the first free place. Ignored if it is already there.
    void add(int id, Size size);
    void remove(int id);
    // Puts a tile where asked, as near as the edges allow; others move down.
    void move(int id, int column, int row);
    void resize(int id, Size size);
private:
    void settle(int fixed);
    std::vector<Placement> tiles_;
};
} // namespace parama::start
