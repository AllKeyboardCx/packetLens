#pragma once
#include <d2d1.h>
#include <string>
#include <vector>

namespace pl {

class D2DContext;

namespace menu {

constexpr float kWidth = 236.f;
constexpr float kRowH = 28.f;
constexpr float kPadV = 6.f;
constexpr float kPadH = 10.f;
constexpr float kSepH = 9.f;

// Empty items are separators; they contribute kSepH and are not clickable.
inline float Height(const std::vector<std::wstring>& items) {
    float h = kPadV * 2.f;
    for (const std::wstring& s : items) h += s.empty() ? kSepH : kRowH;
    return h;
}

// Places a menu at (x, y) + 4 DIP offset, flipping when it would leave bounds.
inline D2D1_RECT_F Place(float x, float y, float width, const std::vector<std::wstring>& items,
                         const D2D1_RECT_F& bounds) {
    const float h = Height(items);
    float left = x + 4.f;
    float top = y + 4.f;
    if (left + width > bounds.right) left = x - width - 4.f;
    if (left < bounds.left) left = bounds.left;
    if (left + width > bounds.right) left = bounds.right - width;
    if (top + h > bounds.bottom) top = y - h - 4.f;
    if (top < bounds.top) top = bounds.top;
    if (top + h > bounds.bottom) top = bounds.bottom - h;
    D2D1_RECT_F r{left, top, left + width, top + h};
    return r;
}

// Returns the index of the item under (x, y), or -1 for padding/separators/outside.
inline int Hit(const D2D1_RECT_F& r, const std::vector<std::wstring>& items, float x, float y) {
    if (x < r.left || x > r.right) return -1;
    float top = r.top + kPadV;
    for (size_t i = 0; i < items.size(); ++i) {
        const float h = items[i].empty() ? kSepH : kRowH;
        if (y >= top && y < top + h) return items[i].empty() ? -1 : static_cast<int>(i);
        top += h;
    }
    return -1;
}

}  // namespace menu

void DrawContextMenu(D2DContext& g, const D2D1_RECT_F& r, const std::vector<std::wstring>& items,
                     int hover, int selected = -1);

}  // namespace pl
