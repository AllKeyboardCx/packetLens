#include "ContextMenu.h"
#include "D2DContext.h"
#include "Gfx.h"
#include "Theme.h"

namespace pl {

void DrawContextMenu(D2DContext& g, const D2D1_RECT_F& r, const std::vector<std::wstring>& items,
                     int hover, int selected) {
    const uint32_t bg = theme::isLight() ? 0xFFFFFFu : 0x121820u;
    gfx::FillRound(g, r, 10.f, bg, theme::isLight() ? 0.99f : 0.98f);
    gfx::StrokeRound(g, r, 10.f, theme::kBorder);

    float top = r.top + menu::kPadV;
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].empty()) {
            gfx::FillRect(g, gfx::Rect(r.left + 8.f, top + 4.f, r.right - 8.f, top + 5.f), theme::kBorder, 0.7f);
            top += menu::kSepH;
            continue;
        }
        const int idx = static_cast<int>(i);
        const D2D1_RECT_F item = gfx::Rect(r.left + 5.f, top + 1.f, r.right - 5.f, top + menu::kRowH - 1.f);
        if (idx == hover) {
            gfx::FillRound(g, item, 7.f, theme::kAccent, 0.24f);
        } else if (idx == selected) {
            gfx::FillRound(g, item, 7.f, theme::kAccent, 0.12f);
        }
        gfx::Text(g, FontId::BodySm, items[i],
                  gfx::Rect(item.left + menu::kPadH, item.top + 5.f, item.right - 6.f, item.bottom),
                  idx == hover ? theme::kText : theme::kTextDim);
        top += menu::kRowH;
    }
}

}  // namespace pl
