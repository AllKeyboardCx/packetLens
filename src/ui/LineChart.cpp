#include "LineChart.h"
#include "Gfx.h"
#include "Theme.h"
#include "../core/Format.h"
#include <algorithm>
#include <cmath>

namespace pl {

namespace {

float XForIndex(const D2D1_RECT_F& plot, int count, int index) {
    const float step = (plot.right - plot.left) / static_cast<float>(std::max(1, count - 1));
    return plot.right - static_cast<float>(count - 1 - index) * step;
}

float YForValue(const D2D1_RECT_F& plot, float value, float ceiling) {
    const float t = ceiling > 0.f ? std::min(1.f, std::max(0.f, value / ceiling)) : 0.f;
    return plot.bottom - t * (plot.bottom - plot.top);
}

ComPtr<ID2D1PathGeometry> BuildLine(ID2D1Factory* factory, const D2D1_RECT_F& plot, const std::vector<float>& data,
                                    float ceiling, bool closedArea) {
    ComPtr<ID2D1PathGeometry> path;
    if (!factory || data.size() < 2) return path;
    if (FAILED(factory->CreatePathGeometry(path.put()))) return path;

    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(path->Open(sink.put()))) return path;

    const int n = static_cast<int>(data.size());
    const float x0 = XForIndex(plot, n, 0);
    const float y0 = YForValue(plot, data[0], ceiling);

    sink->BeginFigure(gfx::Pt(x0, closedArea ? plot.bottom : y0), D2D1_FIGURE_BEGIN_FILLED);
    if (closedArea) sink->AddLine(gfx::Pt(x0, y0));

    float px = x0;
    float py = y0;
    for (int i = 1; i < n; ++i) {
        const float x = XForIndex(plot, n, i);
        const float y = YForValue(plot, data[static_cast<size_t>(i)], ceiling);
        const float cx = (px + x) * 0.5f;
        sink->AddBezier(D2D1_BEZIER_SEGMENT{gfx::Pt(cx, py), gfx::Pt(cx, y), gfx::Pt(x, y)});
        px = x;
        py = y;
    }
    if (closedArea) sink->AddLine(gfx::Pt(px, plot.bottom));
    sink->EndFigure(closedArea ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    sink->Close();
    return path;
}

}  // namespace

float LineChart::NiceCeiling(float v) {
    if (v <= 1.f) return 1024.f;
    const float base = std::pow(10.f, std::floor(std::log10(v)));
    const float f = v / base;
    float nice = 10.f;
    if (f <= 1.f) nice = 1.f;
    else if (f <= 2.f) nice = 2.f;
    else if (f <= 5.f) nice = 5.f;
    return nice * base;
}

void LineChart::draw(D2DContext& g, const D2D1_RECT_F& area, const std::vector<float>& up,
                     const std::vector<float>& down, float hoverX, bool active, D2D1_RECT_F* plotOut,
                     int* hoverIndexOut) {
    D2D1_RECT_F plot = gfx::Rect(area.left + 64.f, area.top + 6.f, area.right - 14.f, area.bottom - 24.f);
    if (plotOut) *plotOut = plot;
    if (hoverIndexOut) *hoverIndexOut = -1;

    const int n = static_cast<int>(std::max(up.size(), down.size()));
    float maxV = 0.f;
    for (float v : up) maxV = std::max(maxV, v);
    for (float v : down) maxV = std::max(maxV, v);
    const float ceiling = std::max(2048.f, NiceCeiling(maxV * 1.25f));

    for (int i = 0; i <= 4; ++i) {
        const float y = plot.bottom - (plot.bottom - plot.top) * (static_cast<float>(i) / 4.f);
        gfx::DashedLine(g, plot.left, y, plot.right, y, theme::kBorder, 0.9f, 1.f, 2.f, 5.f);
        const std::wstring label = FormatRate(static_cast<double>(ceiling) * i / 4.0);
        gfx::TextRight(g, FontId::Label, label, gfx::Rect(plot.left - 86.f, y - 8.f, plot.left - 6.f, y + 8.f),
                       theme::kTextFaint);
    }
    for (int i = 0; i <= 4; ++i) {
        const float x = plot.left + (plot.right - plot.left) * (static_cast<float>(i) / 4.f);
        gfx::FillRect(g, gfx::Rect(x, plot.top, x + 1.f, plot.bottom), theme::kBorder, 0.3f);
        const wchar_t* labels[5] = {L"60s", L"45s", L"30s", L"15s", L"0s"};
        gfx::TextCenter(g, FontId::Label, labels[i],
                        gfx::Rect(x - 22.f, plot.bottom + 6.f, x + 22.f, plot.bottom + 22.f), theme::kTextFaint);
    }

    if (n < 2) {
        gfx::TextCenter(g, FontId::BodySm, active ? L"正在采集…" : L"尚未开始监听",
                        gfx::Rect(plot.left, plot.top, plot.right, plot.bottom), theme::kTextFaint);
        return;
    }

    ID2D1RenderTarget* rt = g.rt();
    ID2D1Factory* factory = g.factory();
    if (!rt || !factory) return;

    struct Series {
        const std::vector<float>& data;
        uint32_t color;
    };
    const Series series[2] = {{down, theme::kDown}, {up, theme::kUp}};

    for (const Series& s : series) {
        if (s.data.size() < 2) continue;
        ComPtr<ID2D1PathGeometry> areaPath = BuildLine(factory, plot, s.data, ceiling, true);
        ComPtr<ID2D1PathGeometry> linePath = BuildLine(factory, plot, s.data, ceiling, false);
        if (!areaPath || !linePath) continue;

        D2D1_GRADIENT_STOP stops[2];
        stops[0].position = 0.f;
        stops[0].color = gfx::C(s.color, 0.34f);
        stops[1].position = 1.f;
        stops[1].color = gfx::C(s.color, 0.02f);
        ComPtr<ID2D1GradientStopCollection> gsc;
        if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, gsc.put()))) {
            D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props{};
            props.startPoint = gfx::Pt(plot.left, plot.top);
            props.endPoint = gfx::Pt(plot.left, plot.bottom);
            ComPtr<ID2D1LinearGradientBrush> fill;
            if (SUCCEEDED(rt->CreateLinearGradientBrush(&props, nullptr, gsc.get(), fill.put()))) {
                rt->FillGeometry(areaPath.get(), fill.get());
            }
        }
        if (auto* brush = g.solid(gfx::C(s.color, 1.f))) {
            rt->DrawGeometry(linePath.get(), brush, 2.f, nullptr);
        }
    }

    if (hoverX >= plot.left && hoverX <= plot.right) {
        const float step = (plot.right - plot.left) / static_cast<float>(std::max(1, n - 1));
        int idx = n - 1 - static_cast<int>(std::lround((plot.right - hoverX) / step));
        idx = std::max(0, std::min(n - 1, idx));
        if (hoverIndexOut) *hoverIndexOut = idx;

        const float x = XForIndex(plot, n, idx);
        gfx::DashedLine(g, x, plot.top, x, plot.bottom, theme::kTextDim, 0.55f, 1.f, 3.f, 4.f);

        const bool hasUp = idx < static_cast<int>(up.size());
        const bool hasDown = idx < static_cast<int>(down.size());
        if (hasUp) {
            const float y = YForValue(plot, up[static_cast<size_t>(idx)], ceiling);
            gfx::FillCircle(g, x, y, 3.4f, theme::kUp);
        }
        if (hasDown) {
            const float y = YForValue(plot, down[static_cast<size_t>(idx)], ceiling);
            gfx::FillCircle(g, x, y, 3.4f, theme::kDown);
        }

        const float age = static_cast<float>(n - 1 - idx) * 0.5f;
        wchar_t head[32];
        std::swprintf(head, 32, L"%.1f 秒前", age);
        const std::wstring upText = hasUp ? FormatRate(up[static_cast<size_t>(idx)]) : L"-";
        const std::wstring downText = hasDown ? FormatRate(down[static_cast<size_t>(idx)]) : L"-";

        const float bw = 138.f;
        const float bh = 72.f;
        float bx = x + 12.f;
        if (bx + bw > plot.right) bx = x - bw - 12.f;
        float by = plot.top + 12.f;
        if (by + bh > plot.bottom) by = plot.bottom - bh;

        gfx::FillRound(g, gfx::Rect(bx, by, bx + bw, by + bh), 9.f, theme::isLight() ? 0xFFFFFFu : 0x0B0F14u, 0.96f);
        gfx::StrokeRound(g, gfx::Rect(bx, by, bx + bw, by + bh), 9.f, theme::kBorder, 1.f);
        gfx::Text(g, FontId::Label, head, gfx::Rect(bx + 10.f, by + 6.f, bx + bw - 8.f, by + 22.f), theme::kTextFaint);
        gfx::FillCircle(g, bx + 14.f, by + 34.f, 3.f, theme::kUp);
        gfx::Text(g, FontId::BodySm, upText, gfx::Rect(bx + 22.f, by + 26.f, bx + bw - 8.f, by + 44.f), theme::kTextDim);
        gfx::FillCircle(g, bx + 14.f, by + 54.f, 3.f, theme::kDown);
        gfx::Text(g, FontId::BodySm, downText, gfx::Rect(bx + 22.f, by + 46.f, bx + bw - 8.f, by + 64.f),
                  theme::kTextDim);
    }
}

}  // namespace pl
