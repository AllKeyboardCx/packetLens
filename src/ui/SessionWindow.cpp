#include "SessionWindow.h"
#include "ContextMenu.h"
#include "Gfx.h"
#include "Theme.h"
#include "../core/CsvExport.h"
#include "../core/Prefs.h"
#include "../core/FilterExpr.h"
#include "../core/Format.h"
#include "../core/Log.h"
#include "../core/Util.h"
#include "../net/FrameParser.h"
#include "../net/Services.h"
#include <dwmapi.h>
#include "WindowStyle.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace pl {
namespace {

const wchar_t* kClassName = L"PacketLensSessionWindow";
constexpr UINT kTimerRefresh = 1;
constexpr int kIdExport = 1;

bool SameSession(const SessionRow& a, const SessionRow& b) {
    return a.proto == b.proto && a.ipA == b.ipA && a.ipB == b.ipB && a.portA == b.portA && a.portB == b.portB;
}
constexpr int kIdClose = 2;
constexpr float kRowH = 24.f;

const std::vector<std::wstring>& MenuItems() {
    static const std::vector<std::wstring> items = {
        L"应用到历史报文（本会话）", L"只按主机 A 过滤", L"只按主机 B 过滤", L"只按端口 B 过滤",
        L"", L"复制端点 A → B", L"复制为 BPF 表达式"};
    return items;
}

void CopyText(HWND owner, const std::wstring& text) {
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
            mem = nullptr;
        }
        if (mem) ::GlobalFree(mem);
    }
    ::CloseClipboard();
}

void ApplyWindowChrome(HWND hwnd) {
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

bool InRect(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

std::wstring Endpoint(const IpAddr& ip, uint16_t port) {
    return ip.v6 ? (L"[" + IpText(ip) + L"]:" + std::to_wstring(port))
                 : (IpText(ip) + L":" + std::to_wstring(port));
}

std::wstring DurationText(uint64_t first, uint64_t last) {
    if (last <= first) return L"0.000 s";
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%.3f s", static_cast<double>(last - first) / 1e6);
    return buf;
}

}  // namespace

bool SessionWindow::create(HWND owner, App* app, FilterCallback onFilter) {
    owner_ = owner;
    app_ = app;
    onFilter_ = std::move(onFilter);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &SessionWindow::WndProc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (!::RegisterClassExW(&wc) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    RECT rc{0, 0, 980, 620};
    ::AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int ww = rc.right - rc.left;
    const int wh = rc.bottom - rc.top;
    POINT origin{0, 0};
    if (owner) ::GetWindowRect(owner, &rc);
    if (owner) {
        origin.x = rc.left + 60;
        origin.y = rc.top + 60;
    }

    hwnd_ = ::CreateWindowExW(0, kClassName, L"PacketLens - 会话视图", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              origin.x, origin.y, ww, wh, owner, nullptr, ::GetModuleHandleW(nullptr), this);
    if (!hwnd_) return false;

    ApplyWindowChrome(hwnd_);
    dpi_ = WindowDpi(hwnd_);
    {
        RECT want{0, 0, ::MulDiv(980, static_cast<int>(dpi_), 96), ::MulDiv(620, static_cast<int>(dpi_), 96)};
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
        ::DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    loadPrefs();
    ::ShowWindow(hwnd_, SW_SHOWNORMAL);
    ::UpdateWindow(hwnd_);
    ::SetTimer(hwnd_, kTimerRefresh, 800, nullptr);
    LogLine(L"session: window opened");
    return true;
}

void SessionWindow::focus() {
    if (!hwnd_) return;
    ::ShowWindow(hwnd_, SW_SHOWNORMAL);
    ::SetForegroundWindow(hwnd_);
}

void SessionWindow::close() {
    if (hwnd_) ::DestroyWindow(hwnd_);
}

LRESULT CALLBACK SessionWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SessionWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<SessionWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SessionWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return self->handle(hwnd, msg, wp, lp);
}

LRESULT SessionWindow::handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint();
            return 0;

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            const float s = dpi_ / 96.f;
            mmi->ptMinTrackSize.x = static_cast<LONG>(760.f * s);
            mmi->ptMinTrackSize.y = static_cast<LONG>(420.f * s);
            return 0;
        }

        case WM_SIZE:
            dpi_ = WindowDpi(hwnd);
            g_.setDpi(dpi_);
            g_.ensureTarget();
            ui::ApplyDwmTitleBar(hwnd);
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_TIMER:
            if (wp == kTimerRefresh) {
                refresh();
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_MOUSEMOVE: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (dragSep_ >= 0) {
                dragColumn(x);
                return 0;
            }
            const int sepNow = InRect(headerRowR_, x, y) ? sepAt(x) : -1;
            if (sepNow != hoverSep_) {
                hoverSep_ = sepNow;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (timelineDrag_) {
                const float top = footerR_.top - 8.f;
                float hgt = top - y;
                if (hgt < 120.f) hgt = 120.f;
                if (hgt > top - listR_.top - 140.f) hgt = top - listR_.top - 140.f;
                timelineH_ = hgt;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (menuOpen_) menuHover_ = menu::Hit(menuR_, menuItems_, x, y);
            hoverId_ = hitTest(x, y);
            hoverRow_ = -1;
            if (InRect(listR_, x, y)) {
                const int idx = static_cast<int>((y - listR_.top) / kRowH);
                const int view = scroll_ + idx;
                if (idx >= 0 && idx < visibleRows() && view < static_cast<int>(rows_.size())) hoverRow_ = view;
            }
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (menuOpen_) {
                const int picked = InRect(menuR_, x, y) ? menu::Hit(menuR_, menuItems_, x, y) : -1;
                menuOpen_ = false;
                menuHover_ = -1;
                ::InvalidateRect(hwnd, nullptr, FALSE);
                if (picked >= 0) applyMenu(picked);
                return 0;
            }
            if (InRect(headerRowR_, x, y)) {
                const int sep = sepAt(x);
                if (sep >= 0) {
                    beginColumnDrag(sep, x);
                    return 0;
                }
            }
            if (sel_ && InRect(timelineR_, x, y) && y <= timelineR_.top + 6.f) {
                timelineDrag_ = true;
                ::SetCapture(hwnd);
                return 0;
            }
            if (InRect(listR_, x, y)) {
                const int gi = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
                if (gi >= 0 && gi < static_cast<int>(view_.size()) && !view_[static_cast<size_t>(gi)].group) {
                    selectRow(gi);
                    return 0;
                }
                if (gi >= 0 && gi < static_cast<int>(view_.size()) && view_[static_cast<size_t>(gi)].group) {
                    const std::wstring key = view_[static_cast<size_t>(gi)].app;
                    if (collapsed_.count(key)) collapsed_.erase(key);
                    else collapsed_.insert(key);
                    buildView();
                    const int maxS = maxScroll();
                    scroll_ = maxS < 0 ? 0 : std::min(scroll_, maxS);
                    ::InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
            }
            const int id = hitTest(x, y);
            if (id == kIdExport) {
                exportCsv();
            } else if (id == kIdClose) {
                ::DestroyWindow(hwnd_);
            } else if (InRect(headerRowR_, x, y)) {
                const int col = hitTestHeader(x);
                const SortBy wanted = col == 4 ? SortBy::Packets : col == 5 ? SortBy::Bytes : col == 6 ? SortBy::Duration : SortBy::Packets;
                if (col == 4 || col == 5 || col == 6) {
                    if (sortBy_ == wanted) {
                        sortDir_ = (sortDir_ == SortDir::Desc) ? SortDir::Asc : SortDir::Desc;
                    } else {
                        sortBy_ = wanted;
                        sortDir_ = SortDir::Desc;
                    }
                    applySort();
                    buildView();
                    scroll_ = 0;
                }
            }
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (InRect(headerRowR_, x, y) && sepAt(x) >= 0) {
                resetColumns();
                return 0;
            }
            if (InRect(listR_, x, y)) {
                const int idx = static_cast<int>((y - listR_.top) / kRowH);
                const int view = scroll_ + idx;
                if (idx >= 0 && idx < visibleRows() && view < static_cast<int>(view_.size())) copyRow(view);
            }
            return 0;
        }

        case WM_LBUTTONUP:
            if (dragSep_ >= 0) {
                dragColumn(static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_);
                dragSep_ = -1;
                ::ReleaseCapture();
                LogLine(L"columns: session resized");
                saveColumnPrefs();
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (timelineDrag_) {
                timelineDrag_ = false;
                ::ReleaseCapture();
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;

        case WM_RBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            int viewIndex = -1;
            if (InRect(listR_, x, y)) viewIndex = static_cast<int>((y - listR_.top) / kRowH) + scroll_;
            openMenu(x, y, viewIndex);
            return 0;
        }

        case WM_CONTEXTMENU:
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) closeMenu();
            break;

        case ui::kMsgThemeChange:
            ui::ApplyDwmTitleBar(hwnd);
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            scrollBy(delta > 0 ? -3 : 3);
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && menuOpen_) {
                closeMenu();
                return 0;
            }
            if (wp == VK_ESCAPE) {
                if (sel_) {
                    sel_.reset();
                    timeline_.clear();
                    timelineTruncated_ = false;
                    ::InvalidateRect(hwnd_, nullptr, FALSE);
                } else {
                    ::DestroyWindow(hwnd_);
                }
            }
            if (wp == VK_UP) scrollBy(-1);
            if (wp == VK_DOWN) scrollBy(1);
            return 0;

        case WM_SETCURSOR: {
            POINT pt{};
            ::GetCursorPos(&pt);
            ::ScreenToClient(hwnd, &pt);
            const float x = static_cast<float>(pt.x) * 96.f / dpi_;
            const float y = static_cast<float>(pt.y) * 96.f / dpi_;
            if (InRect(headerRowR_, x, y) && sepAt(x) >= 0) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
            if (menuOpen_ && InRect(menuR_, x, y)) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            if (sel_ && y >= timelineR_.top - 4.f && y <= timelineR_.top + 6.f) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_SIZENS));
                return TRUE;
            }
            const int id = hitTest(x, y);
            const bool clickable = id >= 0 || InRect(headerRowR_, x, y);
            ::SetCursor(::LoadCursorW(nullptr, clickable ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }

        case WM_DESTROY:
            ::KillTimer(hwnd, kTimerRefresh);
            g_.shutdown();
            hwnd_ = nullptr;
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

void SessionWindow::refresh() {
    if (!app_) return;
    rows_ = app_->sessions().snapshot();
    evicted_ = app_->sessions().evicted();
    applySort();
    buildView();
    if (sel_) {
        bool found = false;
        for (const SessionRow& r : rows_) {
            if (SameSession(r, *sel_)) {
                *sel_ = r;
                found = true;
                break;
            }
        }
        if (found) {
            buildTimeline();
        } else {
            sel_.reset();
            timeline_.clear();
            timelineTruncated_ = false;
        }
    }
    const int maxS = maxScroll();
    if (scroll_ > maxS) scroll_ = maxS < 0 ? 0 : maxS;
}

void SessionWindow::applySort() {
    const bool desc = sortDir_ == SortDir::Desc;
    const SortBy by = sortBy_;
    std::stable_sort(rows_.begin(), rows_.end(), [by, desc](const SessionRow& a, const SessionRow& b) {
        uint64_t va = 0;
        uint64_t vb = 0;
        if (by == SortBy::Bytes) {
            va = a.bytes;
            vb = b.bytes;
        } else if (by == SortBy::Duration) {
            va = a.lastTs - a.firstTs;
            vb = b.lastTs - b.firstTs;
        } else {
            va = a.packets;
            vb = b.packets;
        }
        return desc ? va > vb : va < vb;
    });
}

void SessionWindow::buildView() {
    view_.clear();
    if (rows_.empty()) return;
    struct Group {
        uint32_t pid = 0;
        std::wstring app;
        uint64_t packets = 0;
        uint64_t bytes = 0;
        std::vector<size_t> members;
    };
    std::vector<Group> groups;
    std::map<std::wstring, size_t> index;
    for (size_t i = 0; i < rows_.size(); ++i) {
        const SessionRow& r = rows_[i];
        const std::wstring name = r.app.empty() ? L"未归属进程" : r.app;
        auto it = index.find(name);
        if (it == index.end()) {
            Group g;
            g.pid = r.pid;
            g.app = name;
            g.members.push_back(i);
            index.emplace(name, groups.size());
            groups.push_back(std::move(g));
        } else {
            groups[it->second].members.push_back(i);
        }
    }
    for (Group& g : groups) {
        for (size_t i : g.members) {
            g.packets += rows_[i].packets;
            g.bytes += rows_[i].bytes;
        }
    }
    std::sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) { return a.bytes > b.bytes; });
    for (const Group& g : groups) {
        ViewRow head;
        head.group = true;
        head.pid = g.pid;
        head.app = g.app;
        head.packets = g.packets;
        head.bytes = g.bytes;
        view_.push_back(head);
        if (collapsed_.count(g.app)) continue;
        for (size_t i : g.members) {
            ViewRow vr;
            vr.group = false;
            vr.index = static_cast<int>(i);
            vr.pid = rows_[i].pid;
            vr.app = g.app;
            vr.packets = rows_[i].packets;
            vr.bytes = rows_[i].bytes;
            view_.push_back(vr);
        }
    }
}

void SessionWindow::layout() {
    toolbarR_ = gfx::Rect(18.f, 14.f, w_ - 18.f, 56.f);
    exportR_ = gfx::Rect(toolbarR_.right - 96.f, toolbarR_.top + 6.f, toolbarR_.right, toolbarR_.bottom - 6.f);
    closeR_ = gfx::Rect(exportR_.left - 8.f - 76.f, exportR_.top, exportR_.left - 8.f, exportR_.bottom);
    headerRowR_ = gfx::Rect(18.f, toolbarR_.bottom + 8.f, w_ - 18.f, toolbarR_.bottom + 8.f + 26.f);
    footerR_ = gfx::Rect(18.f, h_ - 40.f, w_ - 18.f, h_ - 16.f);
    listR_ = gfx::Rect(18.f, headerRowR_.bottom, w_ - 18.f, footerR_.top - 8.f);
    if (sel_) {
        const float bottom = footerR_.top - 8.f;
        float top = bottom - timelineH_;
        if (top < listR_.top + 90.f) top = listR_.top + 90.f;
        timelineR_ = gfx::Rect(listR_.left, top, listR_.right, bottom);
        listR_.bottom = top - 6.f;
    } else {
        timelineR_ = gfx::Rect(0.f, 0.f, 0.f, 0.f);
    }
    layoutColumns();
}

int SessionWindow::visibleRows() const {
    return static_cast<int>((listR_.bottom - listR_.top) / kRowH);
}

int SessionWindow::maxScroll() const {
    return static_cast<int>(view_.size()) - visibleRows();
}

void SessionWindow::scrollBy(int rows) {
    const int maxS = maxScroll();
    if (maxS < 0) {
        scroll_ = 0;
    } else {
        scroll_ = std::max(0, std::min(scroll_ + rows, maxS));
    }
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

int SessionWindow::hitTest(float x, float y) const {
    if (InRect(exportR_, x, y)) return kIdExport;
    if (InRect(closeR_, x, y)) return kIdClose;
    return -1;
}

int SessionWindow::hitTestHeader(float x) const {
    if (x >= cA_ && x < cB_) return 0;
    if (x >= cB_ && x < cService_) return 1;
    if (x >= cService_ && x < cProto_) return 2;
    if (x >= cProto_ && x < cPkts_) return 3;
    if (x >= cPkts_ && x < cBytes_) return 4;
    if (x >= cBytes_ && x < cDur_) return 5;
    if (x >= cDur_ && x < cEnd_) return 6;
    return -1;
}

void SessionWindow::copyRow(int viewIndex) {
    if (viewIndex < 0 || viewIndex >= static_cast<int>(view_.size())) return;
    if (view_[static_cast<size_t>(viewIndex)].group) return;
    const SessionRow& r = rows_[static_cast<size_t>(view_[static_cast<size_t>(viewIndex)].index)];
    const std::wstring line = Endpoint(r.ipA, r.portA) + L" -> " + Endpoint(r.ipB, r.portB) + L"  " +
                              ProtoText(r.proto) + L"  " + std::to_wstring(r.packets) + L" 包  " +
                              std::to_wstring(r.bytes) + L" 字节  " + DurationText(r.firstTs, r.lastTs);
    CopyText(hwnd_, line);
    status_ = L"已复制一行到剪贴板";
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::openMenu(float x, float y, int viewIndex) {
    if (viewIndex < 0 || viewIndex >= static_cast<int>(view_.size())) {
        closeMenu();
        return;
    }
    const ViewRow& v = view_[static_cast<size_t>(viewIndex)];
    if (v.group || v.index < 0 || v.index >= static_cast<int>(rows_.size())) {
        closeMenu();
        return;
    }
    menuRow_ = rows_[static_cast<size_t>(v.index)];
    menuItems_ = MenuItems();
    menuR_ = menu::Place(x, y, menu::kWidth, menuItems_, gfx::Rect(0.f, 0.f, w_, h_));
    menuOpen_ = true;
    menuHover_ = -1;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::closeMenu() {
    if (!menuOpen_) return;
    menuOpen_ = false;
    menuHover_ = -1;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::applyMenu(int itemIndex) {
    if (!menuRow_) return;
    const SessionRow& r = *menuRow_;
    std::wstring expr;
    switch (itemIndex) {
        case 0:
            expr = fx::SessionExpr(r);
            status_ = L"已应用到历史报文：" + expr;
            if (onFilter_) onFilter_(expr);
            break;
        case 1:
            expr = fx::HostExpr(r.ipA);
            status_ = L"已应用到历史报文：" + expr;
            if (onFilter_) onFilter_(expr);
            break;
        case 2:
            expr = fx::HostExpr(r.ipB);
            status_ = L"已应用到历史报文：" + expr;
            if (onFilter_) onFilter_(expr);
            break;
        case 3:
            expr = L"port " + std::to_wstring(r.portB);
            status_ = L"已应用到历史报文：" + expr;
            if (onFilter_) onFilter_(expr);
            break;
        case 5: {
            const std::wstring text = Endpoint(r.ipA, r.portA) + L" → " + Endpoint(r.ipB, r.portB);
            CopyText(hwnd_, text);
            status_ = L"已复制端点";
            break;
        }
        case 6: {
            const std::wstring bpf = fx::SessionBpf(r);
            CopyText(hwnd_, bpf);
            status_ = L"已复制 BPF 表达式";
            break;
        }
        default:
            break;
    }
    LogLine(L"session: menu item=" + std::to_wstring(itemIndex) + L" filter=[" + expr + L"]");
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::exportCsv() {
    std::wstring path;
    std::wstring err;
    if (rows_.empty()) {
        status_ = L"没有可导出的会话";
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (!ExportSessionsDialog(hwnd_, rows_, path, err)) {
        if (!err.empty()) {
            status_ = err;
            ::MessageBoxW(hwnd_, err.c_str(), L"导出失败", MB_ICONERROR | MB_OK);
        }
        return;
    }
    status_ = L"已导出 " + std::to_wstring(rows_.size()) + L" 个会话";
    LogLine(L"export: sessions path=" + path + L" rows=" + std::to_wstring(rows_.size()));
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::paint() {
    PAINTSTRUCT ps;
    HDC dc = ::BeginPaint(hwnd_, &ps);
    (void)dc;
    if (!g_.rt()) {
        ::EndPaint(hwnd_, &ps);
        return;
    }
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    const float scale = 96.f / dpi_;
    w_ = static_cast<float>(rc.right) * scale;
    h_ = static_cast<float>(rc.bottom) * scale;
    if (w_ < 520.f) w_ = 520.f;
    if (h_ < 320.f) h_ = 320.f;

    if (g_.beginFrame()) {
        layout();
        gfx::LinearGradientRect(g_, gfx::Rect(0, 0, w_, h_), theme::kBgTop, theme::kBgBottom, 1.f, 1.f);
        drawToolbar();
        drawHeaderRow();
        drawRows();
        drawScrollbar();
        if (sel_) drawTimeline();
        drawFooter();
        if (menuOpen_) DrawContextMenu(g_, menuR_, menuItems_, menuHover_, -1);
        g_.endFrame();
    }
    ::EndPaint(hwnd_, &ps);
}

void SessionWindow::drawToolbar() {
    gfx::Text(g_, FontId::H1, L"会话视图", gfx::Rect(toolbarR_.left, toolbarR_.top + 2.f, toolbarR_.left + 220.f, toolbarR_.top + 30.f),
              theme::kText);
    gfx::Text(g_, FontId::BodySm, L"按五元组聚合的流 · 点击表头可排序",
              gfx::Rect(toolbarR_.left + 2.f, toolbarR_.top + 28.f, toolbarR_.left + 360.f, toolbarR_.bottom),
              theme::kTextFaint);

    {
        const bool hot = hoverId_ == kIdExport;
        gfx::FillRound(g_, exportR_, theme::kRadiusSm, theme::kAccent, hot ? 0.30f : 0.18f);
        gfx::StrokeRound(g_, exportR_, theme::kRadiusSm, theme::kAccent, 0.55f);
        gfx::TextCenter(g_, FontId::BodySm, L"导出 CSV", exportR_, theme::kText);
    }
    {
        const bool hot = hoverId_ == kIdClose;
        gfx::FillRound(g_, closeR_, theme::kRadiusSm, hot ? theme::kCardHover : theme::kCardTop);
        gfx::StrokeRound(g_, closeR_, theme::kRadiusSm, theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, L"关闭", closeR_, theme::kTextDim);
    }
}

int SessionWindow::sepAt(float x) const {
    if (x < cA_ || x > cEnd_) return -1;
    const float tol = 4.f;
    if (std::fabs(x - cB_) <= tol) return 0;
    if (std::fabs(x - cService_) <= tol) return 1;
    if (std::fabs(x - cProto_) <= tol) return 2;
    if (std::fabs(x - cPkts_) <= tol) return 3;
    if (std::fabs(x - cBytes_) <= tol) return 4;
    return -1;
}

void SessionWindow::layoutColumns() {
    const float x0 = headerRowR_.left + 12.f;
    const float right = headerRowR_.right - 12.f;
    float serviceW = std::max(56.f, colW_[0]);
    float protoW = std::max(40.f, colW_[1]);
    float pktsW = std::max(40.f, colW_[2]);
    float bytesW = std::max(48.f, colW_[3]);
    const float durW = std::max(48.f, colW_[4]);
    cA_ = x0;
    cEnd_ = right;
    cDur_ = cEnd_ - durW;
    cBytes_ = cDur_ - bytesW;
    cPkts_ = cBytes_ - pktsW;
    cProto_ = cPkts_ - protoW;
    cService_ = cProto_ - serviceW;
    if (cService_ - cA_ < 120.f) {
        const float deficit = 120.f - (cService_ - cA_);
        serviceW = std::max(56.f, serviceW - deficit * 0.4f);
        protoW = std::max(40.f, protoW - deficit * 0.3f);
        pktsW = std::max(40.f, pktsW - deficit * 0.2f);
        bytesW = std::max(48.f, bytesW - deficit * 0.1f);
        cBytes_ = cDur_ - bytesW;
        cPkts_ = cBytes_ - pktsW;
        cProto_ = cPkts_ - protoW;
        cService_ = cProto_ - serviceW;
    }
    cB_ = cA_ + (cService_ - cA_) * split_;
    if (cB_ < cA_ + 50.f) cB_ = cA_ + 50.f;
    if (cB_ > cService_ - 50.f) cB_ = cService_ - 50.f;
}

void SessionWindow::resetColumns() {
    colW_[0] = 76.f;
    colW_[1] = 52.f;
    colW_[2] = 64.f;
    colW_[3] = 88.f;
    colW_[4] = 84.f;
    split_ = 0.5f;
    layoutColumns();
    saveColumnPrefs();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::beginColumnDrag(int sep, float x) {
    dragSep_ = sep;
    dragStartX_ = x;
    dragStartW_ = sep == 0 ? split_ : colW_[sep - 1];
    ::SetCapture(hwnd_);
}

void SessionWindow::dragColumn(float x) {
    if (dragSep_ < 0) return;
    if (dragSep_ == 0) {
        if (cProto_ > cA_ + 1.f) {
            const float v = (x - cA_) / (cProto_ - cA_);
            split_ = std::min(0.9f, std::max(0.1f, v));
        }
    } else if (dragSep_ == 1) {
        colW_[0] = std::min(std::max(56.f, cProto_ - x), std::max(56.f, cProto_ - cA_ - 120.f));
    } else if (dragSep_ == 2) {
        colW_[1] = std::min(std::max(40.f, cPkts_ - x), std::max(40.f, cPkts_ - cService_ - 40.f));
    } else if (dragSep_ == 3) {
        colW_[2] = std::min(std::max(40.f, cBytes_ - x), std::max(40.f, cBytes_ - cProto_ - 40.f));
    } else if (dragSep_ == 4) {
        colW_[3] = std::min(std::max(48.f, cDur_ - x), std::max(48.f, cDur_ - cPkts_ - 40.f));
    }
    layoutColumns();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::drawHeaderRow() {
    gfx::FillRound(g_, headerRowR_, 8.f, theme::kCardTop);
    gfx::StrokeRound(g_, headerRowR_, 8.f, theme::kBorderSoft);

    layoutColumns();
    if (hoverSep_ >= 0 || dragSep_ >= 0) {
        const int sep = dragSep_ >= 0 ? dragSep_ : hoverSep_;
        const float sx = sep == 0 ? cB_ : sep == 1 ? cProto_ : sep == 2 ? cPkts_ : cBytes_;
        gfx::FillRect(g_, gfx::Rect(sx - 1.f, headerRowR_.top - 3.f, sx + 1.f, headerRowR_.bottom + 3.f),
                      dragSep_ >= 0 ? theme::kAccent : theme::kBorder, 0.95f);
    }

    const float ty = headerRowR_.top + 6.f;
    const uint32_t dim = theme::kTextFaint;
    gfx::Text(g_, FontId::Label, L"A 端点", gfx::Rect(cA_, ty, cB_ - 6.f, headerRowR_.bottom), dim);
    gfx::Text(g_, FontId::Label, L"B 端点", gfx::Rect(cB_, ty, cService_ - 6.f, headerRowR_.bottom), dim);
    gfx::Text(g_, FontId::Label, L"服务", gfx::Rect(cService_, ty, cProto_ - 6.f, headerRowR_.bottom), dim);
    gfx::Text(g_, FontId::Label, L"协议", gfx::Rect(cProto_, ty, cPkts_ - 4.f, headerRowR_.bottom), dim);
    gfx::TextRight(g_, FontId::Label, L"包数", gfx::Rect(cPkts_ - 10.f, ty, cBytes_ - 10.f, headerRowR_.bottom), dim);
    gfx::TextRight(g_, FontId::Label, L"字节", gfx::Rect(cBytes_ - 10.f, ty, cDur_ - 10.f, headerRowR_.bottom), dim);
    gfx::TextRight(g_, FontId::Label, L"时长", gfx::Rect(cDur_ - 10.f, ty, cEnd_, headerRowR_.bottom), dim);

    const wchar_t* mark = sortDir_ == SortDir::Desc ? L"▼" : L"▲";
    const float markX = sortBy_ == SortBy::Packets ? cPkts_ - 6.f : sortBy_ == SortBy::Bytes ? cBytes_ - 6.f : cDur_ - 6.f;
    gfx::Text(g_, FontId::Label, mark, gfx::Rect(markX, ty, markX + 12.f, headerRowR_.bottom), theme::kAccent);
}

void SessionWindow::drawRows() {
    if (view_.empty()) {
        gfx::TextCenter(g_, FontId::Body, L"暂无会话数据",
                        gfx::Rect(listR_.left, listR_.top + 40.f, listR_.right, listR_.top + 90.f), theme::kTextFaint);
        return;
    }
    const int rowsVisible = visibleRows();
    for (int i = 0; i < rowsVisible; ++i) {
        const int idx = scroll_ + i;
        if (idx >= static_cast<int>(view_.size())) break;
        const ViewRow& vr = view_[static_cast<size_t>(idx)];
        const D2D1_RECT_F row = gfx::Rect(listR_.left, listR_.top + i * kRowH, listR_.right,
                                          listR_.top + i * kRowH + kRowH);
        const float ty = row.top + 4.f;
        const float th = row.bottom - 2.f;
        if (vr.group) {
            gfx::FillRound(g_, row, 6.f, theme::kAccent, 0.10f);
            const bool open = collapsed_.count(vr.app) == 0;
            gfx::Text(g_, FontId::BodySm, std::wstring(open ? L"\u25BE  " : L"\u25B8  ") + vr.app,
                      gfx::Rect(cA_, ty, cService_ - 8.f, th), theme::kText);
            gfx::TextRight(g_, FontId::BodySm,
                           std::to_wstring(vr.packets) + L" 包 · " + FormatBytes(vr.bytes),
                           gfx::Rect(cService_, ty, cDur_ - 10.f, th), theme::kTextDim);
            gfx::TextRight(g_, FontId::BodySm,
                           std::to_wstring(collapsed_.count(vr.app) ? 0 : 1),
                           gfx::Rect(cEnd_ - 1.f, ty, cEnd_, th), theme::kTextFaint);
            continue;
        }
        const SessionRow& r = rows_[static_cast<size_t>(vr.index)];
        if (sel_ && SameSession(r, *sel_)) gfx::FillRound(g_, row, 6.f, theme::kAccent, 0.18f);
        else if (idx == hoverRow_) gfx::FillRound(g_, row, 6.f, theme::kCardHover, 0.9f);
        else if ((idx & 1) != 0) gfx::FillRound(g_, row, 6.f, theme::kCardTop, 0.35f);
        gfx::Text(g_, FontId::Mono, Endpoint(r.ipA, r.portA), gfx::Rect(cA_, ty, cB_ - 8.f, th), theme::kText);
        gfx::Text(g_, FontId::Mono, Endpoint(r.ipB, r.portB), gfx::Rect(cB_, ty, cService_ - 8.f, th), theme::kText);
        gfx::Text(g_, FontId::BodySm, ServiceLabel(r.portA < r.portB ? r.portA : r.portB, r.proto),
                  gfx::Rect(cService_, ty, cProto_ - 6.f, th), theme::kOk);
        uint32_t protoColor = theme::kTextDim;
        if (r.proto == 6) protoColor = theme::kDown;
        else if (r.proto == 17) protoColor = theme::kUp;
        else if (r.proto == 1) protoColor = theme::kOk;
        gfx::Text(g_, FontId::BodySm, ProtoText(r.proto), gfx::Rect(cProto_, ty, cPkts_ - 4.f, th), protoColor);
        gfx::TextRight(g_, FontId::BodySm, std::to_wstring(r.packets), gfx::Rect(cPkts_ - 10.f, ty, cBytes_ - 10.f, th),
                       theme::kTextDim);
        gfx::TextRight(g_, FontId::BodySm, FormatBytes(r.bytes), gfx::Rect(cBytes_ - 10.f, ty, cDur_ - 10.f, th),
                       theme::kTextDim);
        gfx::TextRight(g_, FontId::BodySm, DurationText(r.firstTs, r.lastTs), gfx::Rect(cDur_ - 10.f, ty, cEnd_, th),
                       theme::kTextDim);
    }
}

void SessionWindow::drawScrollbar() {
    const int maxS = maxScroll();
    if (maxS <= 0) return;
    const float trackLeft = listR_.right - 5.f;
    const float trackTop = listR_.top + 4.f;
    const float trackBottom = listR_.bottom - 4.f;
    const float trackH = trackBottom - trackTop;
    const float frac = static_cast<float>(visibleRows()) / static_cast<float>(view_.size());
    float thumbH = trackH * frac;
    if (thumbH < 28.f) thumbH = 28.f;
    const float maxOffset = trackH - thumbH;
    const float ratio = static_cast<float>(scroll_) / static_cast<float>(maxS);
    const float thumbTop = trackTop + maxOffset * ratio;
    gfx::FillRound(g_, gfx::Rect(trackLeft, trackTop, trackLeft + 4.f, trackBottom), 2.f, theme::kBorder, 0.55f);
    gfx::FillRound(g_, gfx::Rect(trackLeft, thumbTop, trackLeft + 4.f, thumbTop + thumbH), 2.f, theme::kTextFaint,
                   0.8f);
}

void SessionWindow::selectRow(int viewIndex) {
    if (viewIndex < 0 || viewIndex >= static_cast<int>(view_.size())) return;
    const ViewRow& vr = view_[static_cast<size_t>(viewIndex)];
    if (vr.group || vr.index < 0 || vr.index >= static_cast<int>(rows_.size())) return;
    const SessionRow& r = rows_[static_cast<size_t>(vr.index)];
    if (sel_ && SameSession(*sel_, r)) {
        sel_.reset();
        timeline_.clear();
        timelineTruncated_ = false;
    } else {
        sel_ = r;
        buildTimeline();
    }
    status_.clear();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void SessionWindow::buildTimeline() {
    timeline_.clear();
    timelineTruncated_ = false;
    if (!sel_ || !app_) return;
    std::vector<StoredFrame> frames;
    app_->frames().copyAll(frames);
    bool truncated = false;
    timeline_ = BuildTimeline(frames, *sel_, 400, &truncated);
    timelineTruncated_ = truncated;
}

void SessionWindow::drawTimeline() {
    if (!sel_ || timelineR_.right <= timelineR_.left) return;
    gfx::FillRound(g_, timelineR_, theme::kRadius, theme::kCard, 0.94f);
    gfx::StrokeRound(g_, timelineR_, theme::kRadius, theme::kBorderSoft);
    const float pad = 12.f;
    const float x0 = timelineR_.left + pad;
    const float y0 = timelineR_.top + 32.f;
    const float w = timelineR_.right - pad - x0;
    const uint32_t dim = theme::kTextFaint;
    const float cOffset = x0;
    const float cDir = x0 + 78.f;
    const float cFlags = cDir + 46.f;
    const float cLen = cFlags + 110.f;
    const float cDelta = cLen + 74.f;
    gfx::Text(g_, FontId::Label, L"偏移", gfx::Rect(cOffset, y0, cDir - 6.f, y0 + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"方向", gfx::Rect(cDir, y0, cFlags - 4.f, y0 + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"标志", gfx::Rect(cFlags, y0, cLen - 4.f, y0 + 16.f), dim);
    gfx::TextRight(g_, FontId::Label, L"长度", gfx::Rect(cLen - 4.f, y0, cDelta - 6.f, y0 + 16.f), dim);
    gfx::TextRight(g_, FontId::Label, L"Δ", gfx::Rect(cDelta - 4.f, y0, cDelta + 66.f, y0 + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"备注", gfx::Rect(cDelta + 76.f, y0, timelineR_.right - pad, y0 + 16.f), dim);
    gfx::TextRight(g_, FontId::BodySm,
                   std::to_wstring(timeline_.size()) + L" 帧" + (timelineTruncated_ ? L"（仅前 400 帧）" : L"") +
                       L" · 拖动上边框调高",
                   gfx::Rect(timelineR_.right - 330.f, timelineR_.top + 6.f, timelineR_.right - pad, timelineR_.top + 26.f),
                   dim);
    if (timeline_.empty()) {
        gfx::TextCenter(g_, FontId::BodySm, L"该会话暂无逐包记录（原始帧可能已被环形缓冲淘汰）",
                        gfx::Rect(x0, y0 + 24.f, timelineR_.right - pad, y0 + 52.f), dim);
        return;
    }
    const float rowH = 18.f;
    const int maxRows = std::max(1, static_cast<int>((timelineR_.bottom - 12.f - (y0 + 22.f)) / rowH));
    const uint64_t firstTs = timeline_.front().tsMicros;
    wchar_t buf[128] = {};
    for (int i = 0; i < static_cast<int>(timeline_.size()) && i < maxRows; ++i) {
        const TimelineEvent& ev = timeline_[static_cast<size_t>(i)];
        const float ty = y0 + 22.f + i * rowH;
        const D2D1_RECT_F rowR = gfx::Rect(x0, ty, timelineR_.right - pad, ty + rowH);
        if ((i & 1) != 0) gfx::FillRound(g_, rowR, 4.f, theme::kCardTop, 0.3f);
        std::swprintf(buf, 128, L"%.1f ms", static_cast<double>(ev.tsMicros - firstTs) / 1000.0);
        gfx::Text(g_, FontId::Mono, buf, gfx::Rect(cOffset, ty, cDir - 6.f, ty + rowH), theme::kTextDim);
        gfx::Text(g_, FontId::Mono, ev.reverse ? L"←" : L"→", gfx::Rect(cDir, ty, cFlags - 4.f, ty + rowH),
                  ev.reverse ? theme::kUp : theme::kDown);
        uint32_t flagColor = theme::kTextDim;
        if ((ev.tcpFlags & 0x04) != 0) flagColor = theme::kWarn;
        else if ((ev.tcpFlags & 0x01) != 0) flagColor = theme::kWarn;
        else if ((ev.tcpFlags & 0x02) != 0) flagColor = theme::kOk;
        gfx::Text(g_, FontId::Mono, FlagText(ev.tcpFlags), gfx::Rect(cFlags, ty, cLen - 4.f, ty + rowH), flagColor);
        gfx::TextRight(g_, FontId::Mono, std::to_wstring(ev.len), gfx::Rect(cLen - 4.f, ty, cDelta - 6.f, ty + rowH),
                       theme::kTextDim);
        if (ev.deltaMicros > 0) {
            std::swprintf(buf, 128, L"%.1f", static_cast<double>(ev.deltaMicros) / 1000.0);
            gfx::TextRight(g_, FontId::Mono, buf, gfx::Rect(cDelta - 4.f, ty, cDelta + 66.f, ty + rowH),
                           theme::kTextFaint);
        }
        if (ev.retx) {
            gfx::Text(g_, FontId::BodySm, L"疑似重传", gfx::Rect(cDelta + 76.f, ty, timelineR_.right - pad, ty + rowH),
                      theme::kWarn);
        }
    }
}

void SessionWindow::loadPrefs() {
    float v[6] = {0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
    const std::wstring s = GetPrefStr(L"sessCols");
    if (std::swscanf(s.c_str(), L"%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) {
        static const float kMin[5] = {56.f, 40.f, 40.f, 48.f, 48.f};
        static const float kMax[5] = {400.f, 200.f, 200.f, 300.f, 300.f};
        for (int i = 0; i < 5; ++i) {
            if (v[i] >= kMin[i] && v[i] <= kMax[i]) colW_[i] = v[i];
        }
        if (v[5] >= 0.1f && v[5] <= 0.9f) split_ = v[5];
    }
}

void SessionWindow::saveColumnPrefs() {
    wchar_t buf[128] = {};
    std::swprintf(buf, 128, L"%.0f,%.0f,%.0f,%.0f,%.0f,%.3f", colW_[0], colW_[1], colW_[2], colW_[3], colW_[4],
                  static_cast<double>(split_));
    SetPrefStr(L"sessCols", buf);
}

void SessionWindow::drawFooter() {
    std::wstring left = L"共 " + std::to_wstring(rows_.size()) + L" 个会话 · 按应用分组 · 已聚合 " +
                        std::to_wstring(app_ ? app_->sessions().seen() : 0) + L" 个";
    if (evicted_ > 0) left += L" · 已淘汰 " + std::to_wstring(evicted_) + L" 个";
    gfx::Text(g_, FontId::BodySm, left, gfx::Rect(footerR_.left, footerR_.top, footerR_.right - 320.f, footerR_.bottom),
              theme::kTextFaint);
    if (!status_.empty()) {
        gfx::TextRight(g_, FontId::BodySm, status_, gfx::Rect(footerR_.left + 200.f, footerR_.top, footerR_.right - 220.f, footerR_.bottom),
                       theme::kOk, 0.9f);
    }
    gfx::TextRight(g_, FontId::BodySm, sel_ ? L"点击会话行切换时间线 · Esc 取消选中" : L"双击复制一行 · Esc 关闭",
                   gfx::Rect(footerR_.right - 300.f, footerR_.top, footerR_.right, footerR_.bottom), theme::kTextFaint);
    if (sel_) {
        gfx::Text(g_, FontId::BodySm, L"时间线 · " + Endpoint(sel_->ipA, sel_->portA) + L" ↔ " +
                                           Endpoint(sel_->ipB, sel_->portB),
                  gfx::Rect(listR_.left + 2.f, timelineR_.top + 6.f, timelineR_.right - 260.f, timelineR_.top + 26.f),
                  theme::kText);
    }
}

}  // namespace pl
