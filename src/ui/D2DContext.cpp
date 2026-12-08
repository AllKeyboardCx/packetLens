#include "D2DContext.h"
#include <dxgiformat.h>

namespace pl {

namespace {
struct FontSpec {
    float size;
    DWRITE_FONT_WEIGHT weight;
    DWRITE_FONT_STYLE style;
    bool mono;
};

const FontSpec kFonts[] = {
    {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, false},  // Label
    {13.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STYLE_NORMAL, false},  // Body
    {11.5f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STYLE_NORMAL, false},  // BodySm
    {15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, false},  // H2
    {20.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STYLE_NORMAL, false},  // H1
    {26.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STYLE_NORMAL, false},  // Num
    {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, false},  // NumSm
    {12.5f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STYLE_NORMAL, true},   // Mono
};
}  // namespace

bool D2DContext::init(HWND hwnd, float dpi, std::wstring& err) {
    hwnd_ = hwnd;
    dpi_ = dpi;

    HRESULT hr = ::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr,
                                     reinterpret_cast<void**>(factory_.put()));
    if (FAILED(hr)) {
        err = L"Direct2D factory creation failed (HRESULT=0x" + std::to_wstring(static_cast<unsigned>(hr)) + L")";
        return false;
    }

    hr = ::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                               reinterpret_cast<IUnknown**>(dw_.put()));
    if (FAILED(hr)) {
        err = L"DirectWrite factory creation failed (HRESULT=0x" + std::to_wstring(static_cast<unsigned>(hr)) + L")";
        return false;
    }

    if (!createTextFormats()) {
        err = L"Text format creation failed: no usable font";
        return false;
    }
    if (!ensureTarget()) {
        err = L"Direct2D render target creation failed (hardware and WARP both unavailable)";
        return false;
    }
    return true;
}

bool D2DContext::createTextFormats() {
    const wchar_t* families[] = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Segoe UI"};
    for (int i = 0; i < static_cast<int>(FontId::Count); ++i) {
        const FontSpec& spec = kFonts[i];
        HRESULT hr = E_FAIL;
        for (const wchar_t* fam : families) {
            hr = dw_->CreateTextFormat(fam, nullptr, spec.weight, spec.style, DWRITE_FONT_STRETCH_NORMAL,
                                       spec.size, L"zh-cn", fmts_[i].put());
            if (SUCCEEDED(hr)) break;
        }
        if (FAILED(hr)) return false;
        fmts_[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmts_[i]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
    return true;
}

void D2DContext::shutdown() {
    brushes_.clear();
    rt_.reset();
    for (auto& f : fmts_) f.reset();
    dw_.reset();
    factory_.reset();
}

void D2DContext::setDpi(float dpi) {
    if (dpi <= 0.f) return;
    dpi_ = dpi;
    if (rt_) rt_->SetDpi(dpi_, dpi_);
}

bool D2DContext::ensureTarget() {
    if (!hwnd_ || !factory_) return false;
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    UINT32 w = static_cast<UINT32>(rc.right - rc.left);
    UINT32 h = static_cast<UINT32>(rc.bottom - rc.top);
    if (w == 0 || h == 0) return rt_ ? true : false;

    if (rt_ && w == sizeW_ && h == sizeH_) return true;

    if (!rt_) {
        D2D1_RENDER_TARGET_PROPERTIES rtp{};
        rtp.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
        rtp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        rtp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
        rtp.dpiX = dpi_;
        rtp.dpiY = dpi_;
        rtp.usage = D2D1_RENDER_TARGET_USAGE_NONE;
        rtp.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;

        D2D1_HWND_RENDER_TARGET_PROPERTIES hwp{};
        hwp.hwnd = hwnd_;
        hwp.pixelSize.width = w;
        hwp.pixelSize.height = h;
        hwp.presentOptions = D2D1_PRESENT_OPTIONS_NONE;

        HRESULT hr = factory_->CreateHwndRenderTarget(&rtp, &hwp, rt_.put());
        if (FAILED(hr)) return false;
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        brushes_.clear();
    } else {
        D2D1_SIZE_U sz{};
        sz.width = w;
        sz.height = h;
        if (FAILED(rt_->Resize(&sz))) {
            rt_.reset();
            brushes_.clear();
            return ensureTarget();
        }
        rt_->SetDpi(dpi_, dpi_);
    }
    sizeW_ = w;
    sizeH_ = h;
    return true;
}

bool D2DContext::beginFrame() {
    if (!rt_) return false;
    rt_->BeginDraw();
    return true;
}

void D2DContext::endFrame() {
    if (!rt_) return;
    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        rt_.reset();
        brushes_.clear();
        sizeW_ = sizeH_ = 0;
    }
}

ID2D1SolidColorBrush* D2DContext::solid(D2D1_COLOR_F c) {
    if (!rt_) return nullptr;
    auto q = [](float v) { return static_cast<uint32_t>(v * 255.f + 0.5f) & 0xFFu; };
    uint32_t key = (q(c.r) << 24) | (q(c.g) << 16) | (q(c.b) << 8) | q(c.a);
    auto it = brushes_.find(key);
    if (it != brushes_.end()) return it->second.get();

    ComPtr<ID2D1SolidColorBrush> b;
    if (FAILED(rt_->CreateSolidColorBrush(&c, nullptr, b.put()))) return nullptr;
    ID2D1SolidColorBrush* raw = b.get();
    brushes_.emplace(key, std::move(b));
    return raw;
}

IDWriteTextFormat* D2DContext::fmt(FontId id) const { return fmts_[static_cast<int>(id)].get(); }

}  // namespace pl
