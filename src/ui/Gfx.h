#pragma once
#include "D2DContext.h"
#include <algorithm>
#include <string>

namespace pl::gfx {

inline D2D1_COLOR_F C(uint32_t rgb, float a = 1.f) {
    D2D1_COLOR_F c;
    c.r = static_cast<float>((rgb >> 16) & 0xFF) / 255.f;
    c.g = static_cast<float>((rgb >> 8) & 0xFF) / 255.f;
    c.b = static_cast<float>(rgb & 0xFF) / 255.f;
    c.a = a;
    return c;
}

inline D2D1_RECT_F Rect(float l, float t, float r, float b) {
    D2D1_RECT_F x;
    x.left = l;
    x.top = t;
    x.right = r;
    x.bottom = b;
    return x;
}

inline D2D1_POINT_2F Pt(float x, float y) {
    D2D1_POINT_2F p;
    p.x = x;
    p.y = y;
    return p;
}

inline void FillRect(D2DContext& g, const D2D1_RECT_F& r, uint32_t rgb, float a = 1.f) {
    if (auto* b = g.solid(C(rgb, a))) g.rt()->FillRectangle(&r, b);
}

inline void FillRound(D2DContext& g, const D2D1_RECT_F& r, float rad, uint32_t rgb, float a = 1.f) {
    D2D1_ROUNDED_RECT rr;
    rr.rect = r;
    rr.radiusX = rad;
    rr.radiusY = rad;
    if (auto* b = g.solid(C(rgb, a))) g.rt()->FillRoundedRectangle(&rr, b);
}

inline void StrokeRound(D2DContext& g, const D2D1_RECT_F& r, float rad, uint32_t rgb, float a = 1.f, float w = 1.f) {
    D2D1_ROUNDED_RECT rr;
    rr.rect = r;
    rr.radiusX = rad;
    rr.radiusY = rad;
    if (auto* b = g.solid(C(rgb, a))) g.rt()->DrawRoundedRectangle(&rr, b, w, nullptr);
}

inline void FillCircle(D2DContext& g, float cx, float cy, float r, uint32_t rgb, float a = 1.f) {
    D2D1_ELLIPSE e;
    e.point = Pt(cx, cy);
    e.radiusX = r;
    e.radiusY = r;
    if (auto* b = g.solid(C(rgb, a))) g.rt()->FillEllipse(&e, b);
}

inline void SetAlign(IDWriteTextFormat* f, DWRITE_TEXT_ALIGNMENT h, DWRITE_PARAGRAPH_ALIGNMENT v) {
    if (!f) return;
    f->SetTextAlignment(h);
    f->SetParagraphAlignment(v);
}

inline void Text(D2DContext& g, FontId id, const std::wstring& s, const D2D1_RECT_F& r, uint32_t rgb,
                 float a = 1.f, D2D1_DRAW_TEXT_OPTIONS opt = D2D1_DRAW_TEXT_OPTIONS_CLIP) {
    IDWriteTextFormat* f = g.fmt(id);
    if (!f || !g.rt() || s.empty()) return;
    SetAlign(f, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (auto* b = g.solid(C(rgb, a)))
        g.rt()->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, &r, b, opt, DWRITE_MEASURING_MODE_NATURAL);
}

inline void TextCenter(D2DContext& g, FontId id, const std::wstring& s, const D2D1_RECT_F& r, uint32_t rgb,
                       float a = 1.f) {
    IDWriteTextFormat* f = g.fmt(id);
    if (!f || !g.rt() || s.empty()) return;
    SetAlign(f, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (auto* b = g.solid(C(rgb, a)))
        g.rt()->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, &r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP,
                         DWRITE_MEASURING_MODE_NATURAL);
}

inline void TextRight(D2DContext& g, FontId id, const std::wstring& s, const D2D1_RECT_F& r, uint32_t rgb,
                      float a = 1.f) {
    IDWriteTextFormat* f = g.fmt(id);
    if (!f || !g.rt() || s.empty()) return;
    SetAlign(f, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (auto* b = g.solid(C(rgb, a)))
        g.rt()->DrawText(s.c_str(), static_cast<UINT32>(s.size()), f, &r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP,
                         DWRITE_MEASURING_MODE_NATURAL);
}

inline float TextWidth(D2DContext& g, FontId id, const std::wstring& s) {
    IDWriteTextFormat* f = g.fmt(id);
    if (!f || !g.dw() || s.empty()) return 0.f;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(g.dw()->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f, 4096.f, 128.f, layout.put())))
        return 0.f;
    DWRITE_TEXT_METRICS m{};
    if (FAILED(layout->GetMetrics(&m))) return 0.f;
    return m.widthIncludingTrailingWhitespace;
}

inline void LinearGradientRect(D2DContext& g, const D2D1_RECT_F& r, uint32_t topRgb, uint32_t bottomRgb,
                               float topA, float bottomA) {
    if (!g.rt()) return;
    D2D1_GRADIENT_STOP stops[2];
    stops[0].position = 0.f;
    stops[0].color = C(topRgb, topA);
    stops[1].position = 1.f;
    stops[1].color = C(bottomRgb, bottomA);

    ComPtr<ID2D1GradientStopCollection> gsc;
    if (FAILED(g.rt()->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, gsc.put())))
        return;

    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props{};
    props.startPoint = Pt(r.left, r.top);
    props.endPoint = Pt(r.left, r.bottom);

    ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(g.rt()->CreateLinearGradientBrush(&props, nullptr, gsc.get(), brush.put()))) return;
    g.rt()->FillRectangle(&r, brush.get());
}

inline void DashedLine(D2DContext& g, float x1, float y1, float x2, float y2, uint32_t rgb, float a, float width,
                       float dash, float gap) {
    if (!g.rt() || !g.factory()) return;
    D2D1_STROKE_STYLE_PROPERTIES p{};
    p.startCap = D2D1_CAP_STYLE_FLAT;
    p.endCap = D2D1_CAP_STYLE_FLAT;
    p.dashCap = D2D1_CAP_STYLE_FLAT;
    p.lineJoin = D2D1_LINE_JOIN_MITER;
    p.miterLimit = 10.f;
    p.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    p.dashOffset = 0.f;
    float dashes[2] = {dash, gap};

    ComPtr<ID2D1StrokeStyle> style;
    if (FAILED(g.factory()->CreateStrokeStyle(&p, dashes, 2, style.put()))) return;
    if (auto* b = g.solid(C(rgb, a))) {
        if (width <= 0.01f) width = 1.f;
        g.rt()->DrawLine(Pt(x1, y1), Pt(x2, y2), b, width, style.get());
    }
}

}  // namespace pl::gfx
