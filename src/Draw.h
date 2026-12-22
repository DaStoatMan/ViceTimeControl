// What the menu wants drawn, for whichever script hook draws it. Places and sizes are pixels of a screen 1080 high.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace tc {

constexpr float kScreenHeight = 1080;

struct Item {
    float x, y, w, h;       // a rectangle; for a text X is its left, middle or right edge, and H its height
    uint32_t rgba;          // 0xRRGGBBAA
    std::string text;       // empty: a rectangle
    int align = 0;          // 0 left, 1 middle, 2 right
    bool bold = false;
};
using Drawing = std::vector<Item>;

}  // namespace tc
