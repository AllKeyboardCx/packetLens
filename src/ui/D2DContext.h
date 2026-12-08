#pragma once
#include "../core/Util.h"
#include <d2d1.h>
#include <dwrite.h>
#include <map>

namespace pl {

enum class FontId : int {
    Label = 0,   // 11px label
    Body,        // 13px body
    BodySm,      // 11.5px small
    H2,          // 15px small title
    H1,          // 20px title
    Num,         // 26px metric value
    NumSm,       // 14px small metric
    Mono,        // 12.5px monospace
    Count
};

class D2DContext {
public:
    bool init(HWND hwnd, float dpi, std::wstring& err);
    void shutdown();

    bool ensureTarget();
    bool beginFrame();
    void endFrame();
    void setDpi(float dpi);

    ID2D1HwndRenderTarget* rt() const { return rt_.get(); }
    IDWriteFactory* dw() const { return dw_.get(); }
    ID2D1Factory* factory() const { return factory_.get(); }
    float dpi() const { return dpi_; }

    ID2D1SolidColorBrush* solid(D2D1_COLOR_F c);
    IDWriteTextFormat* fmt(FontId id) const;

private:
    bool createTextFormats();
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> dw_;
    ComPtr<ID2D1HwndRenderTarget> rt_;
    ComPtr<IDWriteTextFormat> fmts_[static_cast<int>(FontId::Count)];
    std::map<uint32_t, ComPtr<ID2D1SolidColorBrush>> brushes_;
    HWND hwnd_ = nullptr;
    float dpi_ = 96.f;
    UINT32 sizeW_ = 0;
    UINT32 sizeH_ = 0;
};

}  // namespace pl
