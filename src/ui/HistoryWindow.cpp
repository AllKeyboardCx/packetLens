#include "HistoryWindow.h"
#include "ContextMenu.h"
#include "Gfx.h"
#include "Theme.h"
#include "../core/CsvExport.h"
#include "../core/PcapExport.h"
#include "../core/PcapWriter.h"
#include "../core/Prefs.h"
#include "../core/FilterExpr.h"
#include "../core/Format.h"
#include "../core/Log.h"
#include "../core/Util.h"
#include "../net/FrameDetail.h"
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include "WindowStyle.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace pl {

namespace {

const wchar_t* kHistoryClass = L"PacketLensHistoryWindow";

constexpr int kIdCombo = 1;
constexpr int kIdApply = 2;
constexpr int kIdClear = 3;
constexpr int kIdExport = 4;
constexpr int kIdRefresh = 5;
constexpr int kIdExportPcap = 6;
constexpr int kMaxRecent = 10;
constexpr int kIdItemBase = 100;

struct Preset {
    const wchar_t* label;
    const wchar_t* expr;
};

const Preset kPresets[] = {
    {L"全部报文", L""},
    {L"TCP", L"tcp"},
    {L"UDP", L"udp"},
    {L"HTTP / HTTPS", L"port 80 or port 443"},
    {L"DNS", L"udp port 53"},
    {L"仅上行", L"up"},
    {L"仅下行", L"down"},
    {L"大包 >1000 字节", L"len>1000"},
    {L"指定主机（改成你的 IP）", L"host 192.168.1.1"},
    {L"指定端口（改成端口号）", L"port 8080"},
};
constexpr int kPresetCount = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));

const std::vector<std::wstring>& PresetItems() {
    static const std::vector<std::wstring> items = [] {
        std::vector<std::wstring> v;
        v.reserve(kPresetCount);
        for (int i = 0; i < kPresetCount; ++i) v.emplace_back(kPresets[i].label);
        return v;
    }();
    return items;
}

constexpr float kRowH = 24.f;
constexpr float kPad = 14.f;

bool InRect(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

std::wstring PortText(const IpAddr& ip, uint16_t port) {
    return ip.v6 ? (L"[" + IpText(ip) + L"]:" + std::to_wstring(port))
                 : (IpText(ip) + L":" + std::to_wstring(port));
}

void DrawButton(D2DContext& g, const D2D1_RECT_F& r, const std::wstring& label, bool hot, bool primary, bool enabled) {
    const uint32_t fill = primary ? theme::kAccent : theme::kCardTop;
    const float alpha = enabled ? (hot ? 0.30f : (primary ? 0.20f : 0.9f)) : 0.4f;
    gfx::FillRound(g, r, 8.f, fill, primary ? alpha : 1.f);
    gfx::StrokeRound(g, r, 8.f, primary ? theme::kAccent : theme::kBorder, enabled ? 0.7f : 0.3f);
    gfx::TextCenter(g, FontId::BodySm, label, r, enabled ? (primary ? theme::kText : theme::kTextDim) : theme::kTextFaint);
}

void CopyToClipboard(HWND owner, const std::wstring& text) {
    if (!::OpenClipboard(owner)) return;
    ::EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* dst = ::GlobalLock(mem);
        if (dst) {
            std::memcpy(dst, text.c_str(), bytes);
            ::GlobalUnlock(mem);
            ::SetClipboardData(CF_UNICODETEXT, mem);
        }
    }
    ::CloseClipboard();
}

LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)id;
    auto* self = reinterpret_cast<HistoryWindow*>(ref);
    if (msg == WM_KEYDOWN && self) {
        if (wp == VK_RETURN) {
            self->applyFilter();
            return 0;
        }
        if (wp == VK_ESCAPE) {
            ::SetFocus(self->hwnd());
            return 0;
        }
    }
    return ::DefSubclassProc(hwnd, msg, wp, lp);
}

void ApplyDarkChrome(HWND hwnd) {
    HMODULE dwm = ::LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT(WINAPI * PfnSetAttr)(HWND, DWORD, LPCVOID, DWORD);
    auto setAttr = reinterpret_cast<PfnSetAttr>(::GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (setAttr) {
        BOOL dark = TRUE;
        setAttr(hwnd, 20, &dark, sizeof(dark));
        setAttr(hwnd, 19, &dark, sizeof(dark));
        int corner = 2;
        setAttr(hwnd, 33, &corner, sizeof(corner));
    }
    ::FreeLibrary(dwm);
}

}  // namespace

bool HistoryWindow::create(HWND owner, App* app) {
    owner_ = owner;
    app_ = app;

    WNDCLASSEXW wc {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &HistoryWindow::WndProc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kHistoryClass;
    LogLine(L"history: create start");
    if (!::RegisterClassExW(&wc) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        LogLine(L"history: RegisterClassEx failed err=" + std::to_wstring(::GetLastError()));
        return false;
    }

    RECT rc {0, 0, 1000, 680};
    ::AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int ww = rc.right - rc.left;
    const int wh = rc.bottom - rc.top;

    RECT ownerRect {};
    ::GetWindowRect(owner, &ownerRect);
    int x = ownerRect.left + 60;
    int y = ownerRect.top + 60;
    if (x + ww > ::GetSystemMetrics(SM_CXSCREEN)) x = ::GetSystemMetrics(SM_CXSCREEN) - ww - 20;
    if (y + wh > ::GetSystemMetrics(SM_CYSCREEN)) y = ::GetSystemMetrics(SM_CYSCREEN) - wh - 20;

    std::wstring title = L"PacketLens · 历史报文";
    if (app_ && app_->fileMode()) {
        const FileSummary fs = app_->fileSummary();
        title = L"PacketLens · 历史报文 · 文件：" + fs.name;
    }
    hwnd_ = ::CreateWindowExW(WS_EX_APPWINDOW, kHistoryClass, title.c_str(),
                              WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, ww, wh, owner, nullptr,
                              ::GetModuleHandleW(nullptr), this);
    if (!hwnd_) {
        LogLine(L"history: CreateWindowEx failed err=" + std::to_wstring(::GetLastError()));
        return false;
    }

    ApplyDarkChrome(hwnd_);
    dpi_ = WindowDpi(hwnd_);
    {
        RECT want{0, 0, ::MulDiv(1000, static_cast<int>(dpi_), 96), ::MulDiv(680, static_cast<int>(dpi_), 96)};
        RECT work{};
        ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        if (want.bottom - want.top > (work.bottom - work.top) - 40)
            want.bottom = want.top + (work.bottom - work.top) - 40;
        ::AdjustWindowRectEx(&want, WS_OVERLAPPEDWINDOW, FALSE, 0);
        ::SetWindowPos(hwnd_, nullptr, 0, 0, want.right - want.left, want.bottom - want.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    std::wstring err;
    if (!g_.init(hwnd_, dpi_, err)) {
        LogLine(L"history: d2d init failed: " + err);
        ::DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }

    loadPrefs();
    rebuild();
    ::ShowWindow(hwnd_, SW_SHOW);
    ::UpdateWindow(hwnd_);
    ::SetTimer(hwnd_, 1, 1000, nullptr);
    LogLine(L"history: window opened");
    return true;
}

void HistoryWindow::focus() {
    if (!hwnd_) return;
    ::ShowWindow(hwnd_, SW_SHOW);
    ::SetForegroundWindow(hwnd_);
    rebuild();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::close() {
    if (hwnd_) ::DestroyWindow(hwnd_);
}

LRESULT CALLBACK HistoryWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    HistoryWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<HistoryWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<HistoryWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return self->handle(hwnd, msg, wp, lp);
}

LRESULT HistoryWindow::handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            edit_ = ::CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT, 0, 0, 10, 10,
                                      hwnd, reinterpret_cast<HMENU>(1001), ::GetModuleHandleW(nullptr), nullptr);
            editFont_ = ::CreateFontW(-::MulDiv(10, static_cast<int>(dpi_), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
            editBrush_ = ::CreateSolidBrush(RGB(0x15, 0x1A, 0x21));
            if (edit_) {
                ::SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
                ::SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(8, 8));
                ::SetWindowSubclass(edit_, EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
            }
            return 0;
        }

        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wp);
            const uint32_t fg = theme::kText;
            const uint32_t bg = theme::kCard;
            ::SetTextColor(dc, RGB((fg >> 16) & 0xFF, (fg >> 8) & 0xFF, fg & 0xFF));
            ::SetBkColor(dc, RGB((bg >> 16) & 0xFF, (bg >> 8) & 0xFF, bg & 0xFF));
            if (editBrush_) ::DeleteObject(editBrush_);
            editBrush_ = ::CreateSolidBrush(RGB((bg >> 16) & 0xFF, (bg >> 8) & 0xFF, bg & 0xFF));
            return reinterpret_cast<LRESULT>(editBrush_);
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint();
            return 0;

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            const float s = dpi_ / 96.f;
            mmi->ptMinTrackSize.x = static_cast<LONG>(780.f * s);
            mmi->ptMinTrackSize.y = static_cast<LONG>(420.f * s);
            return 0;
        }

        case WM_SIZE:
            g_.ensureTarget();
            ui::ApplyDwmTitleBar(hwnd);
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_SETCURSOR: {
            POINT pt{};
            ::GetCursorPos(&pt);
            ::ScreenToClient(hwnd, &pt);
            const float cx = static_cast<float>(pt.x) * 96.f / dpi_;
            const float cy = static_cast<float>(pt.y) * 96.f / dpi_;
            if (selSeq_ != 0 && cx >= detailR_.left && cx <= detailR_.right &&
                cy >= detailR_.top - 5.f && cy <= detailR_.top + 5.f) {
                ::SetCursor(::LoadCursorW(nullptr, splitDrag_ ? IDC_SIZENS : IDC_SIZENS));
                return TRUE;
            }
            if (InRect(headerRowR_, cx, cy) && sepAt(cx) >= 0) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
            if (rowMenuOpen_ && InRect(rowMenuR_, cx, cy)) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            if (comboOpen_ && InRect(comboPopupR_, cx, cy)) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            for (const auto& hit : detailHits_) {
                if (!hit.expr.empty() && InRect(hit.r, cx, cy)) {
                    ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        }

        case ui::kMsgThemeChange:
            ui::ApplyDwmTitleBar(hwnd);
            if (edit_) ::InvalidateRect(edit_, nullptr, TRUE);
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_DPICHANGED: {
            dpi_ = static_cast<float>(HIWORD(wp));
            g_.setDpi(dpi_);
            auto* suggested = reinterpret_cast<RECT*>(lp);
            if (suggested) {
                ::SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                               suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_TIMER:
            if (wp == 1) {
                rebuild();
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_MOUSEMOVE: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (rowMenuOpen_) rowMenuHover_ = menu::Hit(rowMenuR_, rowMenuItems_, x, y);
            if (splitDrag_) {
                const float bottom = footerR_.top - 8.f;
                const float maxH = bottom - (headerRowR_.bottom + 2.f) - 110.f;
                float hgt = bottom - y;
                if (hgt > maxH) hgt = maxH;
                if (hgt < 120.f) hgt = 120.f;
                detailH_ = hgt;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (dragSep_ >= 0) {
                dragColumn(x);
                return 0;
            }
            const int sepNow = InRect(headerRowR_, x, y) ? sepAt(x) : -1;
            if (sepNow != hoverSep_) {
                hoverSep_ = sepNow;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            hoverId_ = hitTest(x, y);
            comboHover_ = (comboOpen_ && InRect(comboPopupR_, x, y))
                              ? menu::Hit(comboPopupR_, comboItems_, x, y)
                              : -1;
            if (InRect(listR_, x, y)) {
                const int row = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
                hoverRow_ = (row >= 0 && row < static_cast<int>(view_.size())) ? row : -1;
            } else {
                hoverRow_ = -1;
            }
            int hoverDetail = -1;
            if (selSeq_ != 0 && InRect(detailR_, x, y)) {
                for (const auto& hit : detailHits_) {
                    if (!hit.expr.empty() && InRect(hit.r, x, y)) {
                        hoverDetail = hit.field;
                        break;
                    }
                }
            }
            if (hoverDetail != detailHover_) {
                detailHover_ = hoverDetail;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;

            // The preset popup overlaps the list, so it has to claim the click first.
            if (comboOpen_) {
                const int picked = InRect(comboPopupR_, x, y) ? menu::Hit(comboPopupR_, comboItems_, x, y) : -1;
                if (picked >= 0 && picked < static_cast<int>(comboKind_.size())) {
                    const int kind = comboKind_[static_cast<size_t>(picked)];
                    if (kind >= 0 && kind < kPresetCount) {
                        if (edit_) ::SetWindowTextW(edit_, kPresets[kind].expr);
                        applyFilter();
                    } else if (kind <= -2) {
                        const int recentIndex = -2 - kind;
                        if (recentIndex >= 0 && recentIndex < static_cast<int>(recent_.size()) && edit_) {
                            ::SetWindowTextW(edit_, recent_[static_cast<size_t>(recentIndex)].c_str());
                            applyFilter();
                        }
                    }
                }
                comboOpen_ = false;
                comboHover_ = -1;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (rowMenuOpen_) {
                const int picked = InRect(rowMenuR_, x, y) ? menu::Hit(rowMenuR_, rowMenuItems_, x, y) : -1;
                rowMenuOpen_ = false;
                rowMenuHover_ = -1;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                if (picked >= 0) applyRowMenu(picked);
                return 0;
            }
            if (InRect(headerRowR_, x, y)) {
                const int sep = sepAt(x);
                if (sep >= 0) {
                    beginColumnDrag(sep, x);
                    return 0;
                }
            }
            if (selSeq_ != 0 && x >= detailR_.left && x <= detailR_.right &&
                y >= detailR_.top - 5.f && y <= detailR_.top + 5.f) {
                splitDrag_ = true;
                ::SetCapture(hwnd);
                return 0;
            }
            if (selSeq_ != 0 && InRect(detailR_, x, y)) {
                for (const auto& hit : detailHits_) {
                    if (!hit.expr.empty() && InRect(hit.r, x, y)) {
                        setFilterText(hit.expr);
                        return 0;
                    }
                }
            }
            if (InRect(listR_, x, y)) {
                const int row = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
                if (row >= 0 && row < static_cast<int>(view_.size())) {
                    selRow_ = row;
                    selSeq_ = view_[static_cast<size_t>(row)].seq;
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            if (InRect(trackR_, x, y)) {
                dragging_ = true;
                dragStartY_ = static_cast<int>(y);
                dragStartRow_ = scroll_;
                ::SetCapture(hwnd);
                return 0;
            }
            if (InRect(comboR_, x, y)) {
                comboOpen_ = !comboOpen_;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            const int id = hitTest(x, y);
            if (id == kIdApply) applyFilter();
            else if (id == kIdClear) clearFilter();
            else if (id == kIdExport) exportCsv();
            else if (id == kIdExportPcap) exportPcap();
            else if (id == kIdRefresh) { rebuild(); ::InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        }

        case WM_LBUTTONUP:
            if (splitDrag_) {
                splitDrag_ = false;
                ::ReleaseCapture();
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (dragSep_ >= 0) {
                dragColumn(static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_);
                dragSep_ = -1;
                ::ReleaseCapture();
                saveColumnPrefs();
                LogLine(L"columns: history resized");
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (dragging_) {
                dragging_ = false;
                ::ReleaseCapture();
            }
            return 0;

        case WM_RBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            openRowMenu(x, y);
            return 0;
        }

        case WM_CONTEXTMENU:
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                const bool changed = comboOpen_ || rowMenuOpen_;
                comboOpen_ = false;
                rowMenuOpen_ = false;
                comboHover_ = -1;
                rowMenuHover_ = -1;
                if (changed) ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;

        case WM_LBUTTONDBLCLK: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (InRect(listR_, x, y)) {
                const int row = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
                copyRow(row);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            scrollBy(-delta / 120 * 3);
            return 0;
        }

        case WM_KEYDOWN:
            if (rowMenuOpen_ && wp == VK_ESCAPE) {
                rowMenuOpen_ = false;
                rowMenuHover_ = -1;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == 'F' && (::GetKeyState(VK_CONTROL) & 0x8000) && edit_) {
                ::SetFocus(edit_);
                return 0;
            }
            if (wp == VK_F5) {
                rebuild();
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == 'C' && (::GetKeyState(VK_CONTROL) & 0x8000) && selRow_ >= 0) {
                copyRow(selRow_);
                return 0;
            }
            if (wp == VK_ESCAPE && comboOpen_) {
                comboOpen_ = false;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_NEXT) scrollBy(visibleRows());
            else if (wp == VK_PRIOR) scrollBy(-visibleRows());
            else if (wp == VK_HOME) scrollBy(-1000000);
            else if (wp == VK_END) scrollBy(1000000);
            return 0;

        case WM_VSCROLL:
            return 0;

        case WM_DESTROY:
            ::KillTimer(hwnd, 1);
            if (edit_) ::RemoveWindowSubclass(edit_, EditProc, 1);
            if (editFont_) { ::DeleteObject(editFont_); editFont_ = nullptr; }
            if (editBrush_) { ::DeleteObject(editBrush_); editBrush_ = nullptr; }
            g_.shutdown();
            hwnd_ = nullptr;
            LogLine(L"history: window closed");
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

void HistoryWindow::layout() {
    toolbarR_ = gfx::Rect(kPad, kPad, w_ - kPad, kPad + 38.f);

    float right = toolbarR_.right;
    refreshR_ = gfx::Rect(right - 60.f, toolbarR_.top, right, toolbarR_.bottom);
    right = refreshR_.left - 8.f;
    exportR_ = gfx::Rect(right - 92.f, toolbarR_.top, right, toolbarR_.bottom);
    right = exportR_.left - 8.f;
    exportPcapR_ = gfx::Rect(right - 84.f, toolbarR_.top, right, toolbarR_.bottom);
    right = exportPcapR_.left - 8.f;
    clearR_ = gfx::Rect(right - 60.f, toolbarR_.top, right, toolbarR_.bottom);
    right = clearR_.left - 8.f;
    applyR_ = gfx::Rect(right - 60.f, toolbarR_.top, right, toolbarR_.bottom);
    right = applyR_.left - 10.f;

    comboR_ = gfx::Rect(toolbarR_.left, toolbarR_.top, toolbarR_.left + 132.f, toolbarR_.bottom);
    editR_ = gfx::Rect(comboR_.right + 8.f, toolbarR_.top, right, toolbarR_.bottom);

    float y = toolbarR_.bottom + 8.f;
    if (!filterError_.empty()) {
        errorR_ = gfx::Rect(kPad, y, w_ - kPad, y + 18.f);
        y += 22.f;
    } else {
        errorR_ = gfx::Rect(0, 0, 0, 0);
    }

    headerRowR_ = gfx::Rect(kPad, y, w_ - kPad, y + 24.f);
    y = headerRowR_.bottom + 2.f;

    footerR_ = gfx::Rect(kPad, h_ - kPad - 20.f, w_ - kPad, h_ - kPad);
    listR_ = gfx::Rect(kPad, y, w_ - kPad - 14.f, footerR_.top - 8.f);
    const float minList = listR_.top + 110.f;
    const float listBottom = footerR_.top - 8.f;
    if (selSeq_ != 0) {
        float top = listBottom - detailH_;
        if (top < minList) top = minList;
        detailR_ = gfx::Rect(listR_.left, top, listR_.right, listBottom);
        listR_.bottom = top - 6.f;
    } else {
        detailR_ = gfx::Rect(0, 0, 0, 0);
    }
    trackR_ = gfx::Rect(listR_.right + 6.f, listR_.top, w_ - kPad, listR_.bottom);
    layoutColumns();

    if (edit_) {
        const float s = dpi_ / 96.f;
        ::SetWindowPos(edit_, nullptr, static_cast<int>(editR_.left * s), static_cast<int>((editR_.top + 4.f) * s),
                       static_cast<int>((editR_.right - editR_.left) * s), static_cast<int>((editR_.bottom - editR_.top - 8.f) * s),
                       SWP_NOZORDER | SWP_NOACTIVATE);
    }

    if (comboOpen_) {
        rebuildComboItems();
        const float popupW = recent_.empty() ? 320.f : 460.f;
        comboPopupR_ = gfx::Rect(comboR_.left, comboR_.bottom + 6.f, comboR_.left + popupW,
                                 comboR_.bottom + 6.f + menu::Height(comboItems_) + 10.f);
    }
}

int HistoryWindow::visibleRows() const {
    return std::max(1, static_cast<int>((listR_.bottom - listR_.top) / kRowH));
}

int HistoryWindow::maxScroll() const {
    return std::max(0, static_cast<int>(view_.size()) - visibleRows());
}

void HistoryWindow::scrollBy(int rows) {
    const int next = std::max(0, std::min(maxScroll(), scroll_ + rows));
    if (next != scroll_) {
        scroll_ = next;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void HistoryWindow::rebuild() {
    if (!app_) return;

    std::vector<StoredFrame> raw;
    app_->frames().copyAll(raw);
    stored_ = raw.size();
    totalSeen_ = app_->frames().totalSeen();

    view_.clear();
    view_.reserve(raw.size());
    for (auto it = raw.rbegin(); it != raw.rend(); ++it) {
        if (filter_.match(*it)) view_.push_back(*it);
    }
    matched_ = view_.size();
    scroll_ = std::max(0, std::min(maxScroll(), scroll_));
}

void HistoryWindow::rememberFilter(const std::wstring& expr) {
    std::wstring trimmed = expr;
    while (!trimmed.empty() && trimmed.front() == L' ') trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && trimmed.back() == L' ') trimmed.pop_back();
    if (trimmed.empty()) return;
    for (auto it = recent_.begin(); it != recent_.end(); ++it) {
        if (*it == trimmed) {
            recent_.erase(it);
            break;
        }
    }
    recent_.insert(recent_.begin(), trimmed);
    if (recent_.size() > static_cast<size_t>(kMaxRecent)) recent_.resize(kMaxRecent);
    std::wstring joined;
    for (size_t i = 0; i < recent_.size(); ++i) {
        if (i) joined += L'\n';
        joined += recent_[i];
    }
    SetPrefStr(L"histRecent", joined);
    rebuildComboItems();
}

void HistoryWindow::rebuildComboItems() {
    comboItems_ = PresetItems();
    comboKind_.clear();
    for (int i = 0; i < kPresetCount; ++i) comboKind_.push_back(i);
    if (!recent_.empty()) {
        comboItems_.push_back(L"");
        comboKind_.push_back(-1);
        for (int i = 0; i < static_cast<int>(recent_.size()); ++i) {
            comboItems_.push_back(L"最近 · " + recent_[static_cast<size_t>(i)]);
            comboKind_.push_back(-2 - i);
        }
    }
}

void HistoryWindow::loadPrefs() {
    recent_.clear();
    const std::wstring joined = GetPrefStr(L"histRecent");
    size_t start = 0;
    while (start < joined.size() && recent_.size() < static_cast<size_t>(kMaxRecent)) {
        const size_t end = joined.find(L'\n', start);
        const std::wstring part = joined.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
        if (!part.empty()) recent_.push_back(part);
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    float a = 0.f, b = 0.f, c = 0.f, d = 0.f;
    const std::wstring cols = GetPrefStr(L"histCols");
    if (std::swscanf(cols.c_str(), L"%f,%f,%f,%f", &a, &b, &c, &d) == 4) {
        if (a >= 90.f && a < 600.f) timeW_ = a;
        if (b >= 28.f && b < 200.f) dirW_ = b;
        if (c >= 48.f && c < 300.f) protoW_ = c;
        if (d >= 44.f && d < 300.f) lenW_ = d;
    }
    rebuildComboItems();
    const std::wstring last = GetPrefStr(L"histFilter");
    if (!last.empty() && edit_) {
        ::SetWindowTextW(edit_, last.c_str());
        applyFilter();
    }
}

void HistoryWindow::saveColumnPrefs() {
    wchar_t buf[128] = {};
    std::swprintf(buf, 128, L"%.0f,%.0f,%.0f,%.0f", timeW_, dirW_, protoW_, lenW_);
    SetPrefStr(L"histCols", buf);
}

void HistoryWindow::applyFilter() {
    if (!edit_) return;
    wchar_t buffer[512] = {};
    ::GetWindowTextW(edit_, buffer, 512);

    FrameFilter candidate;
    std::wstring error;
    if (!candidate.parse(buffer, error)) {
        filterError_ = error;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    filterError_.clear();
    filter_ = candidate;
    scroll_ = 0;
    rebuild();
    status_.clear();
    rememberFilter(std::wstring(buffer));
    SetPrefStr(L"histFilter", std::wstring(buffer));
    LogLine(L"history: filter applied -> [" + std::wstring(buffer) + L"] matched=" + std::to_wstring(matched_) +
            L" stored=" + std::to_wstring(stored_));
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::clearFilter() {
    if (edit_) ::SetWindowTextW(edit_, L"");
    filter_ = FrameFilter();
    filterError_.clear();
    status_.clear();
    scroll_ = 0;
    SetPrefStr(L"histFilter", L"");
    rebuild();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::exportCsv() {
    if (view_.empty()) {
        status_ = L"没有可导出的数据";
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    std::vector<StoredFrame> rows(view_.rbegin(), view_.rend());  // chronological
    std::wstring path;
    std::wstring error;
    if (!ExportFramesDialog(hwnd_, rows, path, error)) {
        status_ = error.empty() ? L"已取消导出" : error;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    wchar_t buffer[512] = {};
    if (edit_) ::GetWindowTextW(edit_, buffer, 512);
    LogLine(L"export: path=" + path + L" rows=" + std::to_wstring(rows.size()) + L" filter=" + buffer);
    status_ = L"已导出 " + std::to_wstring(rows.size()) + L" 条 → " + path;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::exportPcap() {
    if (!app_ || view_.empty()) {
        status_ = L"没有可导出的数据";
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    wchar_t path[MAX_PATH] = {};
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    std::swprintf(path, MAX_PATH, L"packetlens-%04d%02d%02d-%02d%02d%02d.pcap", st.wYear, st.wMonth, st.wDay,
                  st.wHour, st.wMinute, st.wSecond);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"pcap 文件 (*.pcap)\0*.pcap\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"pcap";
    wchar_t exeDir[MAX_PATH] = {};
    ::GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
    if (wchar_t* slash = std::wcsrchr(exeDir, L'\\')) {
        *slash = 0;
        ofn.lpstrInitialDir = exeDir;
    }
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!::GetSaveFileNameW(&ofn)) {
        status_ = L"已取消导出";
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    PcapWriter writer;
    std::wstring err;
    if (!writer.open(path, err)) {
        status_ = err;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    size_t skipped = 0;
    const size_t written = WritePcapFrames(writer, view_, app_->payloads(), &skipped, err);
    writer.close();
    if (written == 0) {
        ::_wremove(path);
        status_ = L"没有可导出的原始字节（缓存已淘汰）";
        LogLine(L"export pcap: no buffered bytes");
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    LogLine(L"export pcap: path=" + std::wstring(path) + L" frames=" + std::to_wstring(written) +
            L" skipped=" + std::to_wstring(skipped));
    status_ = L"已导出 " + std::to_wstring(written) + L" 帧（跳过 " + std::to_wstring(skipped) + L" 帧）";
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring HistoryWindow::FrameLine(const StoredFrame& row) const {
    const std::wstring dirGlyph = (app_ && app_->fileMode()) ? std::wstring(L"–") : (row.outbound ? L"↑" : L"↓");
    return FrameTimeText(row.tsMicros) + L"  " + dirGlyph + L"  " + PortText(row.src, row.srcPort) + L" → " +
           PortText(row.dst, row.dstPort) + L"  " + ProtoText(row.proto) + L"  " + std::to_wstring(row.len) + L" B";
}

void HistoryWindow::copyRow(int viewIndex) {
    if (viewIndex < 0 || viewIndex >= static_cast<int>(view_.size())) return;
    CopyToClipboard(hwnd_, FrameLine(view_[static_cast<size_t>(viewIndex)]));
    status_ = L"已复制一行";
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::openRowMenu(float x, float y) {
    if (!InRect(listR_, x, y)) {
        closeRowMenu();
        return;
    }
    const int row = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
    if (row < 0 || row >= static_cast<int>(view_.size())) {
        closeRowMenu();
        return;
    }
    rowMenuRow_ = row;
    rowMenuFrame_ = view_[static_cast<size_t>(row)];
    rowMenuFrameValid_ = true;
    rowMenuItems_ = {L"作为过滤条件（源+目的）", L"只按源地址过滤", L"只按目的地址过滤", L"",
                     L"复制一行", L"复制为 BPF 表达式"};
    rowMenuR_ = menu::Place(x, y, menu::kWidth, rowMenuItems_, gfx::Rect(0.f, 0.f, w_, h_));
    rowMenuOpen_ = true;
    rowMenuHover_ = -1;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::closeRowMenu() {
    if (!rowMenuOpen_) return;
    rowMenuOpen_ = false;
    rowMenuHover_ = -1;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::applyRowMenu(int itemIndex) {
    if (!rowMenuFrameValid_) return;
    const StoredFrame& f = rowMenuFrame_;
    switch (itemIndex) {
        case 0:
            setFilterText(fx::FrameExpr(f.src, f.srcPort, f.dst, f.dstPort));
            break;
        case 1:
            setFilterText(fx::HostExpr(f.src));
            break;
        case 2:
            setFilterText(fx::HostExpr(f.dst));
            break;
        case 4:
            CopyToClipboard(hwnd_, FrameLine(f));
            status_ = L"已复制一行";
            break;
        case 5: {
            const std::wstring bpf = fx::FrameBpf(f.src, f.srcPort, f.dst, f.dstPort);
            CopyToClipboard(hwnd_, bpf);
            status_ = L"已复制 BPF 表达式";
            break;
        }
        default:
            break;
    }
    LogLine(L"history: row menu item=" + std::to_wstring(itemIndex));
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::setFilterText(const std::wstring& text) {
    if (!edit_) return;
    ::SetWindowTextW(edit_, text.c_str());
    applyFilter();
    status_ = L"已应用过滤：" + text;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

int HistoryWindow::hitTest(float x, float y) const {
    if (comboOpen_ && InRect(comboPopupR_, x, y)) {
        const int idx = static_cast<int>((y - comboPopupR_.top - 6.f) / 28.f);
        if (idx >= 0 && idx < kPresetCount) return kIdItemBase + idx;
        return -1;
    }
    if (InRect(comboR_, x, y)) return kIdCombo;
    if (InRect(applyR_, x, y)) return kIdApply;
    if (InRect(clearR_, x, y)) return kIdClear;
    if (InRect(exportR_, x, y)) return kIdExport;
    if (InRect(exportPcapR_, x, y)) return kIdExportPcap;
    if (InRect(refreshR_, x, y)) return kIdRefresh;
    return -1;
}

void HistoryWindow::paint() {
    PAINTSTRUCT ps {};
    ::BeginPaint(hwnd_, &ps);
    if (!g_.rt()) {
        ::EndPaint(hwnd_, &ps);
        return;
    }

    RECT rc {};
    ::GetClientRect(hwnd_, &rc);
    const float scale = 96.f / dpi_;
    w_ = std::max(760.f, static_cast<float>(rc.right) * scale);
    h_ = std::max(480.f, static_cast<float>(rc.bottom) * scale);

    if (g_.beginFrame()) {
        layout();
        gfx::LinearGradientRect(g_, gfx::Rect(0, 0, w_, h_), theme::kBgTop, theme::kBgBottom, 1.f, 1.f);
        drawToolbar();
        drawHeaderRow();
        drawRows();
        drawScrollbar();
        if (selSeq_ != 0) drawDetail();
        drawFooter();
        if (comboOpen_) drawComboPopup();
        if (rowMenuOpen_) DrawContextMenu(g_, rowMenuR_, rowMenuItems_, rowMenuHover_, -1);
        g_.endFrame();
    }
    ::EndPaint(hwnd_, &ps);
}

void HistoryWindow::drawToolbar() {
    const bool hotCombo = hoverId_ == kIdCombo || comboOpen_;
    gfx::FillRound(g_, comboR_, 8.f, hotCombo ? theme::kCardHover : theme::kCardTop);
    gfx::StrokeRound(g_, comboR_, 8.f, comboOpen_ ? theme::kAccent : theme::kBorder);
    gfx::Text(g_, FontId::BodySm, L"过滤语法 ▾",
              gfx::Rect(comboR_.left + 10.f, comboR_.top + 9.f, comboR_.right - 8.f, comboR_.bottom), theme::kTextDim);

    gfx::StrokeRound(g_, editR_, 8.f, filterError_.empty() ? theme::kBorder : theme::kWarn);

    const bool exportEnabled = !view_.empty();
    DrawButton(g_, applyR_, L"应用", hoverId_ == kIdApply, true, true);
    DrawButton(g_, clearR_, L"清空", hoverId_ == kIdClear, false, true);
    DrawButton(g_, exportR_, L"导出 CSV", hoverId_ == kIdExport, false, exportEnabled);
    DrawButton(g_, exportPcapR_, L"导出 pcap", hoverId_ == kIdExportPcap, false, exportEnabled);
    DrawButton(g_, refreshR_, L"刷新", hoverId_ == kIdRefresh, false, true);

    if (!filterError_.empty()) {
        gfx::Text(g_, FontId::BodySm, L"语法错误：" + filterError_, errorR_, theme::kWarn);
    }
}

int HistoryWindow::sepAt(float x) const {
    if (x < cTime_ || x > cSeq_) return -1;
    const float tol = 4.f;
    if (std::fabs(x - cDir_) <= tol) return 0;
    if (std::fabs(x - cSrc_) <= tol) return 1;
    if (std::fabs(x - cDst_) <= tol) return 2;
    if (std::fabs(x - cProto_) <= tol) return 3;
    if (std::fabs(x - cLen_) <= tol) return 4;
    return -1;
}

void HistoryWindow::layoutColumns() {
    const float x0 = headerRowR_.left;
    const float right = headerRowR_.right;
    float timeW = std::max(90.f, timeW_);
    float dirW = std::max(28.f, dirW_);
    float protoW = std::max(48.f, protoW_);
    float lenW = std::max(44.f, lenW_);
    const float seqW = 60.f;
    float avail = (right - x0) - (timeW + dirW + protoW + lenW + seqW + 16.f);
    if (avail < 120.f) {
        const float deficit = 120.f - avail;
        protoW = std::max(48.f, protoW - deficit * 0.6f);
        lenW = std::max(44.f, lenW - deficit * 0.4f);
        avail = (right - x0) - (timeW + dirW + protoW + lenW + seqW + 16.f);
        if (avail < 60.f) avail = 60.f;
    }
    cTime_ = x0;
    cDir_ = cTime_ + timeW;
    cSrc_ = cDir_ + dirW;
    cSeq_ = right - 14.f;
    const float lenRight = right - seqW - 8.f;
    cLen_ = lenRight - lenW;
    cProto_ = cLen_ - 8.f - protoW;
    cDst_ = cSrc_ + avail * split_;
}

void HistoryWindow::resetColumns() {
    timeW_ = 152.f;
    dirW_ = 40.f;
    protoW_ = 60.f;
    lenW_ = 64.f;
    split_ = 0.5f;
    layoutColumns();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::beginColumnDrag(int sep, float x) {
    dragSep_ = sep;
    dragStartX_ = x;
    dragStartW_ = sep == 2 ? split_ : 0.f;
    ::SetCapture(hwnd_);
}

void HistoryWindow::dragColumn(float x) {
    if (dragSep_ < 0) return;
    if (dragSep_ == 0) {
        timeW_ = std::max(90.f, x - headerRowR_.left);
    } else if (dragSep_ == 1) {
        dirW_ = std::max(28.f, x - cDir_);
    } else if (dragSep_ == 2) {
        const float span = cProto_ - cSrc_;
        if (span > 1.f) split_ = std::min(0.85f, std::max(0.15f, (x - cSrc_) / span));
    } else if (dragSep_ == 3) {
        const float upper = std::max(48.f, cLen_ - 8.f - cSrc_ - 100.f);
        protoW_ = std::min(upper, std::max(48.f, cLen_ - 8.f - x));
    } else if (dragSep_ == 4) {
        const float lenRight = cSeq_ - 68.f;
        lenW_ = std::min(320.f, std::max(44.f, lenRight - x));
    }
    layoutColumns();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void HistoryWindow::drawHeaderRow() {
    layoutColumns();
    if (hoverSep_ >= 0 || dragSep_ >= 0) {
        const int sep = dragSep_ >= 0 ? dragSep_ : hoverSep_;
        const float sx = sep == 0 ? cDir_ : sep == 1 ? cSrc_ : sep == 2 ? cDst_ : sep == 3 ? cProto_ : cLen_;
        gfx::FillRect(g_, gfx::Rect(sx - 1.f, headerRowR_.top - 3.f, sx + 1.f, headerRowR_.bottom + 3.f),
                      dragSep_ >= 0 ? theme::kAccent : theme::kBorder, 0.95f);
    }
    const float x0 = cTime_;
    const float right = cSeq_;

    gfx::FillRound(g_, gfx::Rect(x0 - 6.f, headerRowR_.top, right, headerRowR_.bottom + 2.f), 7.f, theme::kCardTop);
    const float ty = headerRowR_.top + 5.f;
    gfx::Text(g_, FontId::Label, L"时间", gfx::Rect(cTime_, ty, cDir_, ty + 16.f), theme::kTextFaint);
    gfx::Text(g_, FontId::Label, L"方向", gfx::Rect(cDir_, ty, cSrc_, ty + 16.f), theme::kTextFaint);
    gfx::Text(g_, FontId::Label, L"源地址", gfx::Rect(cSrc_, ty, cDst_, ty + 16.f), theme::kTextFaint);
    gfx::Text(g_, FontId::Label, L"目的地址", gfx::Rect(cDst_, ty, cProto_, ty + 16.f), theme::kTextFaint);
    gfx::Text(g_, FontId::Label, L"协议", gfx::Rect(cProto_, ty, cLen_ - 8.f, ty + 16.f), theme::kTextFaint);
    gfx::TextRight(g_, FontId::Label, L"长度", gfx::Rect(cLen_, ty, cLen_ + lenW_, ty + 16.f), theme::kTextFaint);
    gfx::TextRight(g_, FontId::Label, L"序号", gfx::Rect(cSeq_ - 60.f, ty, cSeq_, ty + 16.f), theme::kTextFaint);
}

void HistoryWindow::drawRows() {
    if (app_ && app_->mode() == CaptureMode::Counter) {
        gfx::TextCenter(g_, FontId::BodySm, L"计数器模式没有逐包数据，切换到 Npcap 抓包后这里会显示每个报文",
                        gfx::Rect(listR_.left, listR_.top, listR_.right, listR_.top + 80.f), theme::kTextFaint);
        return;
    }
    if (view_.empty()) {
        gfx::TextCenter(g_, FontId::BodySm, stored_ == 0 ? L"还没有抓到报文" : L"没有匹配的报文，换个过滤条件试试",
                        gfx::Rect(listR_.left, listR_.top, listR_.right, listR_.top + 80.f), theme::kTextFaint);
        return;
    }

    const int rows = visibleRows();
    for (int i = 0; i < rows; ++i) {
        const int index = scroll_ + i;
        if (index >= static_cast<int>(view_.size())) break;
        const StoredFrame& row = view_[static_cast<size_t>(index)];
        const float top = listR_.top + i * kRowH;
        if (index == hoverRow_) {
            gfx::FillRound(g_, gfx::Rect(listR_.left - 6.f, top, listR_.right, top + kRowH - 2.f), 6.f, theme::kCardHover);
        }
        if (index == selRow_) {
            gfx::FillRound(g_, gfx::Rect(listR_.left - 6.f, top, listR_.right, top + kRowH - 2.f), 6.f, theme::kAccent, 0.16f);
            gfx::FillRound(g_, gfx::Rect(listR_.left - 6.f, top + 2.f, listR_.left - 3.f, top + kRowH - 4.f), 2.f,
                           theme::kAccent);
        }
        const float textY = top + 4.f;
        gfx::Text(g_, FontId::Mono, FrameTimeText(row.tsMicros), gfx::Rect(cTime_, textY, cDir_, textY + 16.f),
                  theme::kTextDim);
        const bool noDir = app_ && app_->fileMode();
        gfx::TextCenter(g_, FontId::BodySm, noDir ? L"–" : (row.outbound ? L"↑" : L"↓"),
                        gfx::Rect(cDir_, textY, cDir_ + 22.f, textY + 16.f),
                        noDir ? theme::kTextFaint : (row.outbound ? theme::kUp : theme::kDown));
        gfx::Text(g_, FontId::Mono, PortText(row.src, row.srcPort), gfx::Rect(cSrc_, textY, cDst_ - 6.f, textY + 16.f),
                  theme::kText);
        gfx::Text(g_, FontId::Mono, PortText(row.dst, row.dstPort), gfx::Rect(cDst_, textY, cProto_ - 6.f, textY + 16.f),
                  theme::kText);
        const uint32_t protoColor = row.proto == 6 ? theme::kAccent : (row.proto == 17 ? theme::kDown : theme::kTextDim);
        gfx::Text(g_, FontId::BodySm, ProtoText(row.proto), gfx::Rect(cProto_, textY, cLen_ - 8.f, textY + 16.f), protoColor);
        gfx::TextRight(g_, FontId::Mono, std::to_wstring(row.len), gfx::Rect(cLen_, textY, cLen_ + lenW_, textY + 16.f),
                       theme::kTextDim);
        gfx::TextRight(g_, FontId::Label, std::to_wstring(static_cast<unsigned long long>(view_.size() - index)),
                       gfx::Rect(cSeq_ - 60.f, textY + 1.f, cSeq_, textY + 16.f), theme::kTextFaint);
    }
}

void HistoryWindow::drawScrollbar() {
    const int total = static_cast<int>(view_.size());
    if (total <= visibleRows()) return;

    gfx::FillRound(g_, trackR_, 4.f, theme::kBorder, 0.35f);
    const float trackH = trackR_.bottom - trackR_.top;
    const float visibleFrac = static_cast<float>(visibleRows()) / static_cast<float>(total);
    float thumbH = std::max(28.f, trackH * visibleFrac);
    const float maxS = static_cast<float>(maxScroll());
    const float t = maxS > 0.f ? static_cast<float>(scroll_) / maxS : 0.f;
    const float thumbTop = trackR_.top + (trackH - thumbH) * t;
    gfx::FillRound(g_, gfx::Rect(trackR_.left + 2.f, thumbTop, trackR_.right - 2.f, thumbTop + thumbH), 4.f,
                   theme::kTextFaint, 0.55f);
}

namespace {

std::wstring FirstLines(const std::wstring& s, int maxLines) {
    int lines = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\n' && ++lines >= maxLines) return s.substr(0, i);
    }
    return s;
}

}  // namespace

void HistoryWindow::drawDetail() {
    if (selSeq_ == 0 || detailR_.right <= detailR_.left) return;
    gfx::FillRound(g_, detailR_, 10.f, theme::kCard, 0.92f);
    const float pad = 12.f;
    PayloadEntry entry;
    const bool have = app_ && app_->payloads().get(selSeq_, entry);
    std::wstring title = L"报文详情  #" + std::to_wstring(selSeq_);
    if (have) {
        title += L"  ·  " + std::to_wstring(entry.caplen) + L" / " + std::to_wstring(entry.origLen) + L" 字节";
    }
    gfx::Text(g_, FontId::Label, title,
              gfx::Rect(detailR_.left + pad, detailR_.top + 8.f, detailR_.left + 460.f, detailR_.top + 28.f),
              theme::kText);
    gfx::TextRight(g_, FontId::BodySm, L"拖动上边框调整高度 · 双击行复制",
                   gfx::Rect(detailR_.left, detailR_.top + 8.f, detailR_.right - pad, detailR_.top + 28.f),
                   theme::kTextFaint);
    const D2D1_RECT_F body = gfx::Rect(detailR_.left + pad, detailR_.top + 32.f, detailR_.right - pad,
                                       detailR_.bottom - pad + 4.f);
    if (!have) {
        gfx::TextCenter(g_, FontId::BodySm, L"原始字节已被覆盖（只保留最近 4096 条报文）", body, theme::kTextFaint);
        return;
    }
    const float midX = body.left + (body.right - body.left) * 0.44f;
    gfx::FillRound(g_, gfx::Rect(midX - 7.f, body.top, midX - 6.f, body.bottom), 1.f, theme::kBorder, 0.9f);
    const int maxLines = std::max(4, static_cast<int>((body.bottom - body.top - 6.f) / 17.f));
    const std::vector<FieldRow> fields = DecodeFrameDetail(entry.bytes.data(), entry.caplen);
    const uint8_t frameProto =
        (selRow_ >= 0 && selRow_ < static_cast<int>(view_.size())) ? view_[static_cast<size_t>(selRow_)].proto : 0;
    detailHits_.clear();
    for (int i = 0; i < static_cast<int>(fields.size()) && i < maxLines; ++i) {
        const FieldRow& f = fields[static_cast<size_t>(i)];
        std::wstring line(static_cast<size_t>(f.depth) * 2, L' ');
        line += f.name;
        if (!f.value.empty()) line += L": " + f.value;
        const D2D1_RECT_F rowR = gfx::Rect(body.left, body.top + i * 17.f, midX - 14.f, body.top + i * 17.f + 17.f);
        const std::wstring expr = fx::FieldFilter(f.name, f.value, frameProto);
        if (!expr.empty() && detailHover_ == i) gfx::FillRound(g_, rowR, 4.f, theme::kAccent, 0.18f);
        gfx::Text(g_, FontId::Mono, line, rowR, expr.empty() ? theme::kTextDim : theme::kAccent);
        if (!expr.empty()) {
            DetailHit hit;
            hit.r = rowR;
            hit.expr = expr;
            hit.field = i;
            detailHits_.push_back(hit);
        }
    }
    gfx::Text(g_, FontId::Mono, FirstLines(HexDump(entry.bytes.data(), entry.caplen), maxLines),
              gfx::Rect(midX, body.top, body.right, body.bottom), theme::kTextFaint);
}

void HistoryWindow::drawFooter() {
    std::wstring left;
    if (!view_.empty()) {
        const int first = scroll_ + 1;
        const int last = std::min(static_cast<int>(view_.size()), scroll_ + visibleRows());
        left = L"显示第 " + std::to_wstring(first) + L"–" + std::to_wstring(last) + L" 条，共 " +
               std::to_wstring(view_.size()) + L" 条";
    } else {
        left = L"无数据";
    }
    left += L" · 匹配 " + std::to_wstring(matched_) + L" / 共 " + std::to_wstring(stored_) + L" 条";
    if (totalSeen_ > FrameStore::kCapacity) {
        left += L" · 仅保留最近 " + std::to_wstring(FrameStore::kCapacity) + L" 条";
    }
    gfx::Text(g_, FontId::BodySm, left, gfx::Rect(footerR_.left, footerR_.top, footerR_.right - 320.f, footerR_.bottom),
              theme::kTextFaint);

    if (!status_.empty()) {
        gfx::TextRight(g_, FontId::BodySm, status_, footerR_, theme::kOk);
    } else {
        gfx::TextRight(g_, FontId::BodySm, L"双击一行可复制 · 滚轮滚动 · 过滤支持 or 组合",
                       gfx::Rect(footerR_.right - 360.f, footerR_.top, footerR_.right, footerR_.bottom), theme::kTextFaint);
    }
}

void HistoryWindow::drawComboPopup() {
    int selected = -1;
    wchar_t buffer[512] = {};
    if (edit_) ::GetWindowTextW(edit_, buffer, 512);
    for (int i = 0; i < kPresetCount; ++i) {
        if (std::wcscmp(buffer, kPresets[i].expr) == 0) {
            selected = i;
            break;
        }
    }
    rebuildComboItems();
    DrawContextMenu(g_, comboPopupR_, comboItems_, comboHover_, selected);
}

}  // namespace pl
