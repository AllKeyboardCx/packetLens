#include "MainWindow.h"
#include "Gfx.h"
#include "Theme.h"
#include "WindowStyle.h"
#include "../core/Format.h"
#include "../core/Log.h"
#include "../core/CsvExport.h"
#include "../net/FrameParser.h"
#include "../core/Format.h"
#include "../core/SummaryExport.h"
#include "../core/Util.h"
#include <commdlg.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pl {

namespace {

const wchar_t* kClassName = L"PacketLensMainWindow";
constexpr UINT kMsgAutoStart = WM_APP + 1;

constexpr int kIdStart = 1;
constexpr int kIdCombo = 2;
constexpr int kIdElevate = 3;
constexpr int kIdHistory = 4;
constexpr int kIdSession = 5;
constexpr int kIdOpenFile = 6;
constexpr int kIdCloseFile = 7;
constexpr int kIdAppCombo = 8;
constexpr int kIdAppClear = 9;
constexpr int kIdBpf = 11;
constexpr int kIdBpfOk = 12;
constexpr int kIdBpfCancel = 13;
constexpr int kIdReplayPlay = 14;
constexpr int kIdReplaySpeed = 15;
constexpr int kIdAutoStop = 16;
constexpr int kIdTheme = 10;
constexpr int kIdAppItemBase = 200;
constexpr int kIdItemBase = 100;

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

void SplitValue(const std::wstring& text, std::wstring& value, std::wstring& unit) {
    const size_t pos = text.find(L' ');
    if (pos == std::wstring::npos) {
        value = text;
        unit.clear();
    } else {
        value = text.substr(0, pos);
        unit = text.substr(pos + 1);
    }
}

}  // namespace

bool MainWindow::create(HINSTANCE inst, int showCmd) {
    inst_ = inst;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &MainWindow::WndProc;
    wc.hInstance = inst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (!::RegisterClassExW(&wc) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    RECT rc{0, 0, 1220, 800};
    ::AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int ww = rc.right - rc.left;
    const int wh = rc.bottom - rc.top;
    const int sx = (::GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    const int sy = (::GetSystemMetrics(SM_CYSCREEN) - wh) / 2;

    hwnd_ = ::CreateWindowExW(0, kClassName, L"PacketLens - 实时网络流量", WS_OVERLAPPEDWINDOW, sx, sy, ww, wh,
                              nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    ApplyWindowChrome(hwnd_);
    dpi_ = WindowDpi(hwnd_);
    {
        RECT want{0, 0, ::MulDiv(1220, static_cast<int>(dpi_), 96), ::MulDiv(800, static_cast<int>(dpi_), 96)};
        RECT work{};
        ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int maxH = (work.bottom - work.top) - 40;
        if (want.bottom - want.top > maxH) want.bottom = want.top + maxH;
        ::AdjustWindowRectEx(&want, WS_OVERLAPPEDWINDOW, FALSE, 0);
        ::SetWindowPos(hwnd_, nullptr, 0, 0, want.right - want.left, want.bottom - want.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    std::wstring err;
    if (!g_.init(hwnd_, dpi_, err)) {
        ::MessageBoxW(hwnd_, err.c_str(), L"PacketLens 启动失败", MB_ICONERROR | MB_OK);
        return false;
    }

    app_.initialize();

    {
        int argc = 0;
        LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
        if (argv) {
            if (argc > 1) {
                const std::wstring candidate = argv[1];
                if (::GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    if (!app_.loadFile(candidate)) LogLine(L"file: cli load failed " + app_.lastError());
                }
            }
            ::LocalFree(argv);
        }
    }

    ::ShowWindow(hwnd_, showCmd);
    ::UpdateWindow(hwnd_);
    {
        RECT client {};
        ::GetClientRect(hwnd_, &client);
        LogLine(L"window: dpi=" + std::to_wstring(static_cast<int>(dpi_)) + L" clientPx=" +
                std::to_wstring(client.right) + L"x" + std::to_wstring(client.bottom) + L" screenPx=" +
                std::to_wstring(::GetSystemMetrics(SM_CXSCREEN)) + L"x" + std::to_wstring(::GetSystemMetrics(SM_CYSCREEN)));
    }
    ::SetTimer(hwnd_, 1, 33, nullptr);
    lastTick_ = QpcNow();
    ::PostMessageW(hwnd_, kMsgAutoStart, 0, 0);
    return true;
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return ::DefWindowProcW(hwnd, msg, wp, lp);
    return self->handle(hwnd, msg, wp, lp);
}

LRESULT MainWindow::handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint();
            return 0;

        case kMsgAutoStart:
            if (app_.state() == CaptureState::Idle && !app_.fileMode()) app_.start();
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_SIZE: {
            const float dpi = WindowDpi(hwnd);
            if (dpi != dpi_) {
                dpi_ = dpi;
                g_.setDpi(dpi_);
            }
            g_.ensureTarget();
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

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

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            RECT min{0, 0, ::MulDiv(1000, static_cast<int>(dpi_), 96), ::MulDiv(700, static_cast<int>(dpi_), 96)};
            ::AdjustWindowRectEx(&min, WS_OVERLAPPEDWINDOW, FALSE, 0);
            mmi->ptMinTrackSize.x = min.right - min.left;
            mmi->ptMinTrackSize.y = min.bottom - min.top;
            return 0;
        }

        case WM_TIMER:
            if (wp == 1) onTimer();
            return 0;

        case WM_MOUSEMOVE: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            onMouseMove(x, y);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.f / dpi_;
            if (chartPlotR_.right > chartPlotR_.left && InRect(chartPlotR_, x, y)) {
                chartDrag_ = true;
                chartDragStartX_ = x;
                chartDragCurX_ = x;
                chartSelInfo_.clear();
                ::SetCapture(hwnd_);
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            onClick(x, y);
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (!chartDrag_) break;
            chartDrag_ = false;
            ::ReleaseCapture();
            const float x1 = std::min(chartDragStartX_, chartDragCurX_);
            const float x2 = std::max(chartDragStartX_, chartDragCurX_);
            chartDragStartX_ = -1.f;
            chartDragCurX_ = -1.f;
            const float plotW = chartPlotR_.right - chartPlotR_.left;
            if (plotW <= 1.f || x2 - x1 < 4.f) {
                chartSelLo_ = chartSelHi_ = -1.f;
                chartSelInfo_.clear();
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            chartSelLo_ = std::max(0.f, std::min(1.f, (x1 - chartPlotR_.left) / plotW));
            chartSelHi_ = std::max(0.f, std::min(1.f, (x2 - chartPlotR_.left) / plotW));
            int total = static_cast<int>(snap_.upHistory.size());
            int span = std::min(chartSpan_, total);
            if (span >= 2) {
                const int start = total - span;
                int lo = start + static_cast<int>(std::lround(chartSelLo_ * (span - 1)));
                int hi = start + static_cast<int>(std::lround(chartSelHi_ * (span - 1)));
                lo = std::max(start, std::min(lo, total - 1));
                hi = std::max(lo, std::min(hi, total - 1));
                double sumUp = 0.0;
                double sumDown = 0.0;
                int count = 0;
                for (int i = lo; i <= hi; ++i) {
                    sumUp += snap_.upHistory[static_cast<size_t>(i)];
                    sumDown += snap_.downHistory[static_cast<size_t>(i)];
                    ++count;
                }
                if (count > 0) {
                    wchar_t buf[256] = {};
                    std::swprintf(buf, 256, L"框选 %.1f s · 上行均 %ls · 下行均 %ls", count * 0.5,
                                  FormatRate(sumUp / count).c_str(), FormatRate(sumDown / count).c_str());
                    chartSelInfo_ = buf;
                }
            }
            LogLine(L"chart: selection " + chartSelInfo_);
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ::ScreenToClient(hwnd_, &pt);
            const float mx = static_cast<float>(pt.x) * 96.f / dpi_;
            const float my = static_cast<float>(pt.y) * 96.f / dpi_;
            if (InRect(chartR_, mx, my)) {
                static const int spans[] = {120, 60, 30, 12};
                int idx = 0;
                for (int i = 0; i < 4; ++i) {
                    if (spans[i] == chartSpan_) idx = i;
                }
                idx += GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
                idx = std::max(0, std::min(3, idx));
                chartSpan_ = spans[idx];
                SetPrefInt(L"chartSpan", chartSpan_);
                chartSelLo_ = chartSelHi_ = -1.f;
                chartSelInfo_.clear();
                LogLine(L"chart: span samples=" + std::to_wstring(chartSpan_));
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_SETCURSOR: {
            POINT pt{};
            ::GetCursorPos(&pt);
            ::ScreenToClient(hwnd, &pt);
            const float x = static_cast<float>(pt.x) * 96.f / dpi_;
            const float y = static_cast<float>(pt.y) * 96.f / dpi_;
            if (hitTest(x, y) >= 0) ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
            else ::SetCursor(::LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }

        case WM_CHAR: {
            if (!bpfOpen_) break;
            const wchar_t ch = static_cast<wchar_t>(wp);
            if (ch == L'\r') {
                applyBpf();
                return 0;
            }
            if (ch == L'\x1b') {
                bpfOpen_ = false;
                bpfError_.clear();
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ch == L'\b') {
                if (!bpfInput_.empty()) bpfInput_.pop_back();
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ch >= 32 && ch != 127 && bpfInput_.size() < 120) {
                bpfInput_.push_back(ch);
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && (chartSelLo_ >= 0.f || chartSelHi_ >= 0.f)) {
                chartSelLo_ = chartSelHi_ = -1.f;
                chartSelInfo_.clear();
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_ESCAPE && comboOpen_) {
                comboOpen_ = false;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;

        case WM_DESTROY:
            ::KillTimer(hwnd, 1);
            if (history_) {
                history_->close();
                history_.reset();
            }
            if (session_) {
                session_->close();
                session_.reset();
            }
            app_.shutdown();
            g_.shutdown();
            ::PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

void MainWindow::openHistoryWithFilter(const std::wstring& expr) {
    if (!history_ || !history_->hwnd()) {
        history_ = std::make_unique<HistoryWindow>();
        if (!history_->create(hwnd_, &app_)) {
            history_.reset();
            return;
        }
    }
    history_->setFilterText(expr);
    history_->focus();
    LogLine(L"main: history filter <- " + expr);
}

void MainWindow::onTimer() {
    const int64_t now = QpcNow();
    double dt = lastTick_ ? QpcDelta(lastTick_, now) : 0.0;
    lastTick_ = now;
    if (dt > 0.0 && dt < 0.5) app_.tick(dt);

    if (++appTick_ >= 15) {
        appTick_ = 0;
        apps_ = app_.appList();
    }
    refreshSnapshot();
    if (autoStopMode_ != 0 && app_.state() == CaptureState::Capturing && !app_.fileMode()) {
        std::wstring reason;
        if (autoStopMode_ <= 2) {
            const double limitSec = autoStopMode_ == 1 ? 60.0 : 300.0;
            const double elapsed = liveStartMs_ ? static_cast<double>(GetTickCount64() - liveStartMs_) / 1000.0 : 0.0;
            if (elapsed >= limitSec) {
                reason = limitSec < 61.0 ? L"抓到 1 分钟" : L"抓到 5 分钟";
            }
        } else {
            const uint64_t limitBytes = autoStopMode_ == 3 ? 100ull * 1024ull * 1024ull : 500ull * 1024ull * 1024ull;
            const uint64_t total = snap_.upBytes + snap_.downBytes;
            const uint64_t delta = total > liveBytesBase_ ? total - liveBytesBase_ : 0;
            if (delta >= limitBytes) {
                reason = autoStopMode_ == 3 ? L"累计 100 MB" : L"累计 500 MB";
            }
        }
        if (!reason.empty()) {
            app_.stop();
            exportSummary(reason);
            autoStopMode_ = 0;
        }
    }
    const double k = dt > 0.0 ? std::min(1.0, dt * 9.0) : 0.4;
    dispUp_ += (snap_.upRate - dispUp_) * k;
    dispDown_ += (snap_.downRate - dispDown_) * k;

    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::refreshSnapshot() { snap_ = app_.snapshot(); }

void MainWindow::computeLayout() {
    const float pad = theme::kPad;

    headerR_ = gfx::Rect(pad, 14.f, w_ - pad, 58.f);
    const float cy = (headerR_.top + headerR_.bottom) * 0.5f;

    startBtnR_ = gfx::Rect(w_ - pad - 126.f, cy - 18.f, w_ - pad, cy + 18.f);
    comboR_ = gfx::Rect(startBtnR_.left - 12.f - 180.f, cy - 18.f, startBtnR_.left - 12.f, cy + 18.f);
    historyBtnR_ = gfx::Rect(comboR_.left - 8.f - 84.f, cy - 18.f, comboR_.left - 8.f, cy + 18.f);
    sessionBtnR_ = gfx::Rect(historyBtnR_.left - 8.f - 72.f, cy - 18.f, historyBtnR_.left - 8.f, cy + 18.f);
    fileBtnR_ = gfx::Rect(sessionBtnR_.left - 8.f - 96.f, cy - 18.f, sessionBtnR_.left - 8.f, cy + 18.f);
    themeBtnR_ = gfx::Rect(fileBtnR_.left - 8.f - 34.f, cy - 18.f, fileBtnR_.left - 8.f, cy + 18.f);

    float y = headerR_.bottom + 12.f;

    if (!app_.fileMode()) {
        appRowR_ = gfx::Rect(pad, y, w_ - pad, y + 32.f);
        appBtnR_ = gfx::Rect(pad + 46.f, y + 4.f, pad + 46.f + 236.f, y + 28.f);
        appClearR_ = gfx::Rect(appBtnR_.right + 8.f, y + 4.f, appBtnR_.right + 8.f + 60.f, y + 28.f);
        bpfBtnR_ = gfx::Rect(appClearR_.right + 10.f, y + 4.f, appClearR_.right + 10.f + 122.f, y + 28.f);
        bpfPanelR_ = gfx::Rect(bpfBtnR_.left, y + 34.f, bpfBtnR_.left + 470.f, y + 34.f + 118.f);
        bpfOkR_ = gfx::Rect(bpfPanelR_.right - 12.f - 64.f, bpfPanelR_.bottom - 34.f, bpfPanelR_.right - 12.f,
                            bpfPanelR_.bottom - 10.f);
        bpfCancelR_ = gfx::Rect(bpfOkR_.left - 8.f - 64.f, bpfOkR_.top, bpfOkR_.left - 8.f, bpfOkR_.bottom);
        autoStopR_ = gfx::Rect(bpfBtnR_.right + 10.f, y + 4.f, bpfBtnR_.right + 10.f + 150.f, y + 28.f);
        y += 42.f;
    } else {
        appRowR_ = gfx::Rect(0, 0, 0, 0);
        appBtnR_ = gfx::Rect(0, 0, 0, 0);
        appClearR_ = gfx::Rect(0, 0, 0, 0);
        bpfBtnR_ = gfx::Rect(0, 0, 0, 0);
        bpfPanelR_ = gfx::Rect(0, 0, 0, 0);
        bpfOkR_ = gfx::Rect(0, 0, 0, 0);
        bpfCancelR_ = gfx::Rect(0, 0, 0, 0);
        autoStopR_ = gfx::Rect(0, 0, 0, 0);
        appOpen_ = false;
        bpfOpen_ = false;
    }

    showBanner_ = false;
    showElevate_ = false;
    showFileBanner_ = false;
    const CaptureState st = app_.state();
    if (app_.fileMode()) {
        const FileSummary fs = app_.fileSummary();
        showBanner_ = true;
        showFileBanner_ = true;
        std::wstring text = L"离线文件：" + (fs.name.empty() ? L"（未命名）" : fs.name);
        if (app_.fileLoading()) {
            wchar_t pct[48];
            std::swprintf(pct, 48, L" · 解析中 %.0f%%", static_cast<double>(app_.fileProgress()) * 100.0);
            text += pct;
        } else if (!app_.fileError().empty()) {
            text += L" · 解析失败：" + app_.fileError();
        } else {
            text += L" · " + std::to_wstring(fs.packets) + L" 包 · " + FormatBytes(fs.bytes);
        }
        bannerText_ = text;
    } else if (!app_.pcapAvailable()) {
        showBanner_ = true;
        bannerText_ = L"未检测到 Npcap，当前使用系统接口计数器（真实流量，但没有逐包信息）";
    } else if (!app_.elevated() && app_.mode() != CaptureMode::Pcap) {
        showBanner_ = true;
        showElevate_ = true;
        bannerText_ = L"当前为普通权限，网卡抓包被系统拒绝；可继续用计数器查看速率，或提权以逐包抓包";
    }
    if (!summaryBanner_.empty()) {
        showBanner_ = true;
        showFileBanner_ = false;
        showElevate_ = false;
        bannerText_ = summaryBanner_;
    }
    if (showBanner_) {
        bannerR_ = gfx::Rect(pad, y, w_ - pad, y + 38.f);
        y += 38.f + 12.f;
        elevateBtnR_ = gfx::Rect(bannerR_.right - 152.f, bannerR_.top + 7.f, bannerR_.right - 10.f, bannerR_.bottom - 7.f);
        closeFileBtnR_ = showFileBanner_ ? elevateBtnR_ : gfx::Rect(0, 0, 0, 0);
    } else {
        bannerR_ = gfx::Rect(0, 0, 0, 0);
        elevateBtnR_ = gfx::Rect(0, 0, 0, 0);
        closeFileBtnR_ = gfx::Rect(0, 0, 0, 0);
    }

    if (app_.fileMode() && app_.replayReady()) {
        replayBarR_ = gfx::Rect(pad, y, w_ - pad, y + 30.f);
        replayPlayR_ = gfx::Rect(replayBarR_.left + 8.f, replayBarR_.top + 4.f, replayBarR_.left + 40.f,
                                 replayBarR_.bottom - 4.f);
        speedR_ = gfx::Rect(replayBarR_.right - 64.f, replayBarR_.top + 4.f, replayBarR_.right - 8.f,
                            replayBarR_.bottom - 4.f);
        replayTimeR_ = gfx::Rect(speedR_.left - 110.f, replayBarR_.top, speedR_.left - 8.f, replayBarR_.bottom);
        replayTrackR_ = gfx::Rect(replayPlayR_.right + 12.f, (replayBarR_.top + replayBarR_.bottom) * 0.5f,
                                  replayTimeR_.left - 12.f, (replayBarR_.top + replayBarR_.bottom) * 0.5f);
        y += 30.f + 10.f;
    } else {
        replayBarR_ = gfx::Rect(0, 0, 0, 0);
        replayPlayR_ = gfx::Rect(0, 0, 0, 0);
        replayTrackR_ = gfx::Rect(0, 0, 0, 0);
        replayTimeR_ = gfx::Rect(0, 0, 0, 0);
        speedR_ = gfx::Rect(0, 0, 0, 0);
    }

    cardsR_ = gfx::Rect(pad, y, w_ - pad, y + 96.f);
    y += 96.f + 12.f;

    const float statusH = 22.f;
    statusR_ = gfx::Rect(pad, h_ - pad - statusH, w_ - pad, h_ - pad);

    const float bottomH = 156.f;
    const float bottomTop = statusR_.top - 10.f - bottomH;
    float chartBottom = bottomTop - 12.f;
    if (chartBottom < y + 150.f) chartBottom = y + 150.f;
    chartR_ = gfx::Rect(pad, y, w_ - pad, chartBottom);

    const float contentW = w_ - pad * 2.f;
    listR_ = gfx::Rect(pad, chartR_.bottom + 12.f, pad + contentW * 0.62f, chartR_.bottom + 12.f + bottomH);
    protoR_ = gfx::Rect(listR_.right + 12.f, listR_.top, w_ - pad, listR_.bottom);
    (void)st;

    if (comboOpen_) {
        const int count = static_cast<int>(app_.adapters().size());
        const int visible = std::max(1, std::min(count, 9));
        const float popupH = static_cast<float>(visible) * 30.f + 12.f;
        comboPopupR_ = gfx::Rect(comboR_.left, comboR_.bottom + 6.f, comboR_.left + 360.f, comboR_.bottom + 6.f + popupH);
    } else {
        comboPopupR_ = gfx::Rect(0, 0, 0, 0);
    }

    if (appOpen_) {
        const int visible = std::max(1, std::min(static_cast<int>(apps_.size()) + 1, 9));
        const float popupH = static_cast<float>(visible) * 28.f + 10.f;
        appPopupR_ = gfx::Rect(appBtnR_.left, appBtnR_.bottom + 6.f, appBtnR_.left + 340.f,
                               appBtnR_.bottom + 6.f + popupH);
    } else {
        appPopupR_ = gfx::Rect(0, 0, 0, 0);
    }
}

int MainWindow::hitTest(float x, float y) const {
    if (appOpen_ && InRect(appPopupR_, x, y)) {
        const int idx = static_cast<int>((y - appPopupR_.top - 5.f) / 28.f);
        return kIdAppItemBase + idx;
    }
    if (appBtnR_.right > appBtnR_.left) {
        if (InRect(appBtnR_, x, y)) return kIdAppCombo;
        if (app_.appFilterPid() != 0 && InRect(appClearR_, x, y)) return kIdAppClear;
    }
    if (comboOpen_ && InRect(comboPopupR_, x, y)) {
        const int idx = static_cast<int>((y - comboPopupR_.top - 6.f) / 30.f);
        const int count = static_cast<int>(app_.adapters().size());
        if (idx >= 0 && idx < count) return kIdItemBase + idx;
        return -1;
    }
    if (bpfBtnR_.right > bpfBtnR_.left && InRect(bpfBtnR_, x, y)) return kIdBpf;
    if (bpfOpen_) {
        if (InRect(bpfOkR_, x, y)) return kIdBpfOk;
        if (InRect(bpfCancelR_, x, y)) return kIdBpfCancel;
    }
    if (InRect(replayPlayR_, x, y)) return kIdReplayPlay;
    if (InRect(speedR_, x, y)) return kIdReplaySpeed;
    if (InRect(autoStopR_, x, y)) return kIdAutoStop;
    if (InRect(themeBtnR_, x, y)) return kIdTheme;
    if (InRect(startBtnR_, x, y)) return kIdStart;
    if (InRect(comboR_, x, y)) return kIdCombo;
    if (InRect(historyBtnR_, x, y)) return kIdHistory;
    if (InRect(sessionBtnR_, x, y)) return kIdSession;
    if (InRect(fileBtnR_, x, y)) return kIdOpenFile;
    if (showElevate_ && InRect(elevateBtnR_, x, y)) return kIdElevate;
    if (showFileBanner_ && InRect(closeFileBtnR_, x, y)) return kIdCloseFile;
    return -1;
}

void MainWindow::onMouseMove(float x, float y) {
    if (chartDrag_) {
        chartDragCurX_ = x;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    int id = hitTest(x, y);
    if (comboOpen_ && InRect(comboPopupR_, x, y)) {
        const int idx = static_cast<int>((y - comboPopupR_.top - 6.f) / 30.f);
        comboHover_ = id >= 0 ? idx : -1;
    } else {
        comboHover_ = -1;
    }
    hover_ = id;
    chartHoverX_ = InRect(chartPlotR_, x, y) && chartPlotR_.right > chartPlotR_.left ? x : -1.f;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::onClick(float x, float y) {
    const int id = hitTest(x, y);
    LogLine(L"main: click dip=(" + std::to_wstring(static_cast<int>(x)) + L"," + std::to_wstring(static_cast<int>(y)) +
            L") id=" + std::to_wstring(id));

    if (appOpen_) {
        if (id >= kIdAppItemBase) {
            const size_t index = static_cast<size_t>(id - kIdAppItemBase);
            if (index == 0) {
                app_.setAppFilter(0);
            } else if (index - 1 < apps_.size() && apps_[index - 1].pid != 0) {
                app_.setAppFilter(apps_[index - 1].pid);
            }
        }
        appOpen_ = false;
        return;
    }

    if (id == kIdAppCombo) {
        appOpen_ = !appOpen_;
        comboOpen_ = false;
        return;
    }
    if (id == kIdAppClear) {
        app_.setAppFilter(0);
        return;
    }
    if (id == kIdBpf) {
        bpfOpen_ = !bpfOpen_;
        if (bpfOpen_) {
            bpfInput_ = app_.bpf();
            bpfError_.clear();
            ::SetFocus(hwnd_);
        }
        return;
    }
    if (id == kIdBpfCancel) {
        bpfOpen_ = false;
        bpfError_.clear();
        return;
    }
    if (id == kIdBpfOk) {
        applyBpf();
        return;
    }
    if (bpfOpen_ && !InRect(bpfPanelR_, x, y)) {
        bpfOpen_ = false;
        bpfError_.clear();
    }
    if (id == kIdReplayPlay) {
        app_.setReplayPlaying(!app_.replayPlaying());
        return;
    }
    if (id == kIdReplaySpeed) {
        const float cur = app_.replaySpeed();
        const float next = cur < 0.75f ? 1.f : (cur < 1.5f ? 2.f : (cur < 2.5f ? 5.f : 0.5f));
        app_.setReplaySpeed(next);
        return;
    }
    if (id == kIdAutoStop) {
        autoStopMode_ = (autoStopMode_ + 1) % 5;
        liveBytesBase_ = snap_.upBytes + snap_.downBytes;
        liveStartMs_ = GetTickCount64();
        LogLine(L"autostop: mode=" + std::to_wstring(autoStopMode_));
        return;
    }
    if (app_.fileMode() && app_.replayReady() && y >= replayBarR_.top && y <= replayBarR_.bottom &&
        x >= replayTrackR_.left && x <= replayTrackR_.right) {
        const float w = replayTrackR_.right - replayTrackR_.left;
        const double frac = w > 1.f ? static_cast<double>((x - replayTrackR_.left) / w) : 0.0;
        app_.seekReplay(frac);
        return;
    }
    if (id == kIdTheme) {
        toggleTheme();
        return;
    }

    if (comboOpen_) {
        if (id >= kIdItemBase) {
            const int index = id - kIdItemBase;
            const bool wasRunning = app_.state() != CaptureState::Idle;
            if (wasRunning) app_.stop();
            app_.select(index);
            if (wasRunning) app_.start();
        }
        comboOpen_ = false;
        ::SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        return;
    }

    if (id == kIdStart) {
        if (app_.state() == CaptureState::Idle) {
            summaryBanner_.clear();
            app_.start();
            liveStartMs_ = GetTickCount64();
            liveBytesBase_ = snap_.upBytes + snap_.downBytes;
        } else if (app_.state() == CaptureState::Capturing) {
            app_.stop();
        }
        return;
    }
    if (id == kIdCombo) {
        comboOpen_ = !comboOpen_;
        return;
    }
    if (id == kIdHistory) {
        if (!history_ || !history_->hwnd()) {
            history_ = std::make_unique<HistoryWindow>();
            if (!history_->create(hwnd_, &app_)) history_.reset();
        } else {
            history_->focus();
        }
        return;
    }
    if (id == kIdSession) {
        if (!session_ || !session_->hwnd()) {
            session_ = std::make_unique<SessionWindow>();
            if (!session_->create(hwnd_, &app_, [this](const std::wstring& e) { openHistoryWithFilter(e); })) {
                session_.reset();
            }
        } else {
            session_->focus();
        }
        return;
    }
    if (id == kIdOpenFile) {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"抓包文件 (*.pcap;*.pcapng)\0*.pcap;*.pcapng\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"打开抓包文件";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
        if (::GetOpenFileNameW(&ofn)) {
            if (!app_.loadFile(file)) {
                const std::wstring err = app_.lastError();
                ::MessageBoxW(hwnd_, err.empty() ? L"无法打开该文件" : err.c_str(), L"打开失败", MB_ICONERROR | MB_OK);
            }
        }
        return;
    }
    if (id == kIdCloseFile) {
        app_.closeFile();
        return;
    }
    if (id == kIdElevate) {
        if (app_.relaunchElevated()) {
            ::PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        }
        return;
    }
}

void MainWindow::toggleTheme() {
    if (theme::isLight()) theme::applyDark();
    else theme::applyLight();

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PacketLens", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) == ERROR_SUCCESS) {
        DWORD value = theme::isLight() ? 1u : 0u;
        RegSetValueExW(key, L"theme", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
        RegCloseKey(key);
    }

    ui::ApplyDwmTitleBar(hwnd_);
    if (history_ && history_->hwnd()) ::PostMessageW(history_->hwnd(), ui::kMsgThemeChange, 0, 0);
    if (session_ && session_->hwnd()) ::PostMessageW(session_->hwnd(), ui::kMsgThemeChange, 0, 0);
    LogLine(std::wstring(L"theme: switched to ") + (theme::isLight() ? L"light" : L"dark"));
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::loadThemePref() {
    HKEY key = nullptr;
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\PacketLens", 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        if (RegQueryValueExW(key, L"theme", nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size) == ERROR_SUCCESS &&
            type == REG_DWORD && value == 1) {
            theme::applyLight();
        }
        RegCloseKey(key);
    }
    ui::ApplyDwmTitleBar(hwnd_);
    LogLine(std::wstring(L"theme: startup ") + (theme::isLight() ? L"light" : L"dark"));
}

void MainWindow::paint() {
    if (!themeLoaded_) {
        themeLoaded_ = true;
        loadThemePref();
        {
            const int span = GetPrefInt(L"chartSpan", 120);
            if (span == 120 || span == 60 || span == 30 || span == 12) chartSpan_ = span;
        }
    }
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
    if (w_ < 640.f) w_ = 640.f;
    if (h_ < 420.f) h_ = 420.f;

    if (g_.beginFrame()) {
        computeLayout();
        drawBackground();
        drawHeader();
        drawAppRow();
        drawBanner();
        drawReplayBar();
        drawCards();
        drawChart();
        drawBottom();
        drawStatus();
        if (comboOpen_) drawComboPopup();
        if (appOpen_) drawAppPopup();
        if (bpfOpen_) drawBpfPanel();
        g_.endFrame();
    }
    ::EndPaint(hwnd_, &ps);
}

void MainWindow::drawBackground() { gfx::LinearGradientRect(g_, gfx::Rect(0, 0, w_, h_), theme::kBgTop, theme::kBgBottom, 1.f, 1.f); }

void MainWindow::drawHeader() {
    const float cy = (headerR_.top + headerR_.bottom) * 0.5f;

    gfx::FillCircle(g_, headerR_.left + 14.f, cy, 13.f, theme::kAccent, 0.16f);
    gfx::FillCircle(g_, headerR_.left + 14.f, cy, 6.f, theme::kAccent);

    gfx::Text(g_, FontId::H1, L"PacketLens", gfx::Rect(headerR_.left + 38.f, headerR_.top + 2.f, headerR_.left + 260.f, headerR_.top + 28.f),
              theme::kText);
    gfx::Text(g_, FontId::BodySm, L"网络流量监听与分析 · Direct2D",
              gfx::Rect(headerR_.left + 40.f, headerR_.top + 26.f, headerR_.left + 300.f, headerR_.top + 44.f),
              theme::kTextFaint);

    {
        const bool hot = hover_ == kIdHistory;
        gfx::FillRound(g_, historyBtnR_, theme::kRadiusSm, hot ? theme::kCardHover : theme::kCardTop);
        gfx::StrokeRound(g_, historyBtnR_, theme::kRadiusSm, theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, L"历史报文", historyBtnR_, theme::kTextDim);
    }
    {
        const bool hot = hover_ == kIdSession;
        gfx::FillRound(g_, sessionBtnR_, theme::kRadiusSm, hot ? theme::kCardHover : theme::kCardTop);
        gfx::StrokeRound(g_, sessionBtnR_, theme::kRadiusSm, theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, L"会话", sessionBtnR_, theme::kTextDim);
    }
    {
        const bool hot = hover_ == kIdOpenFile;
        gfx::FillRound(g_, fileBtnR_, theme::kRadiusSm, theme::kAccent, hot ? 0.26f : 0.14f);
        gfx::StrokeRound(g_, fileBtnR_, theme::kRadiusSm, theme::kAccent, 0.45f);
        gfx::TextCenter(g_, FontId::BodySm, L"打开文件", fileBtnR_, theme::kText);
    }

    {
        const bool hot = hover_ == kIdTheme;
        gfx::FillRound(g_, themeBtnR_, theme::kRadiusSm, hot ? theme::kCardHover : theme::kCardTop);
        gfx::StrokeRound(g_, themeBtnR_, theme::kRadiusSm, theme::kBorder);
        const float tx = (themeBtnR_.left + themeBtnR_.right) * 0.5f;
        if (theme::isLight()) {
            gfx::FillCircle(g_, tx, cy, 6.f, theme::kWarn);
            if (auto* b = g_.solid(gfx::C(theme::kWarn))) {
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 3.14159265f / 4.f;
                    g_.rt()->DrawLine(gfx::Pt(tx + std::cos(a) * 9.f, cy + std::sin(a) * 9.f),
                                      gfx::Pt(tx + std::cos(a) * 12.f, cy + std::sin(a) * 12.f), b, 1.6f, nullptr);
                }
            }
        } else {
            gfx::FillCircle(g_, tx, cy, 9.f, theme::kAccent, 0.85f);
            gfx::FillCircle(g_, tx + 4.f, cy - 3.f, 8.f, theme::kBgTop);
        }
    }

    // adapter combo
    const bool comboHot = hover_ == kIdCombo || comboOpen_;
    gfx::FillRound(g_, comboR_, theme::kRadiusSm, comboHot ? theme::kCardHover : theme::kCardTop);
    gfx::StrokeRound(g_, comboR_, theme::kRadiusSm, comboOpen_ ? theme::kAccent : theme::kBorder);
    std::wstring adapterName = L"选择网卡…";
    if (const Adapter* ad = app_.currentAdapter()) {
        adapterName = ad->name;
        if (!ad->ipText.empty() && ad->ipText != L"无 IPv4") adapterName += L" · " + ad->ipText;
    }
    gfx::Text(g_, FontId::Body, adapterName, gfx::Rect(comboR_.left + 12.f, comboR_.top + 9.f, comboR_.right - 26.f, comboR_.bottom),
              theme::kText);
    // chevron
    if (auto* b = g_.solid(gfx::C(theme::kTextFaint))) {
        const float cx = comboR_.right - 14.f;
        g_.rt()->DrawLine(gfx::Pt(cx - 4.f, cy - 2.f), gfx::Pt(cx, cy + 2.f), b, 1.4f, nullptr);
        g_.rt()->DrawLine(gfx::Pt(cx, cy + 2.f), gfx::Pt(cx + 4.f, cy - 2.f), b, 1.4f, nullptr);
    }

    // start / stop button
    const CaptureState st = app_.state();
    const bool running = st == CaptureState::Capturing;
    const bool busy = st == CaptureState::Stopping;
    const uint32_t accent = running ? theme::kWarn : theme::kOk;
    const bool hot = hover_ == kIdStart;
    gfx::FillRound(g_, startBtnR_, theme::kRadiusSm, accent, hot ? 0.26f : 0.16f);
    gfx::StrokeRound(g_, startBtnR_, theme::kRadiusSm, accent, busy ? 0.25f : 0.55f);
    const wchar_t* label = busy ? L"停止中…" : (running ? L"停止监听" : L"开始监听");
    const uint32_t btnText = theme::isLight() ? (running ? 0x8C2E2E : 0x0B5A3C) : (running ? 0xFFD9D9 : 0xD8FFEA);
    gfx::TextCenter(g_, FontId::Body, label, startBtnR_, btnText, busy ? 0.5f : 1.f);
}

void MainWindow::drawBanner() {
    if (!showBanner_) return;
    const uint32_t tint = showFileBanner_ ? 0x151B2A : 0x2A1F12;
    const uint32_t edge = showFileBanner_ ? theme::kAccent : theme::kUp;
    gfx::FillRound(g_, bannerR_, theme::kRadiusSm, tint, 0.9f);
    gfx::StrokeRound(g_, bannerR_, theme::kRadiusSm, edge, 0.35f);

    const bool hasButton = showElevate_ || showFileBanner_;
    const float textRight = hasButton ? elevateBtnR_.left - 12.f : bannerR_.right - 12.f;
    gfx::Text(g_, FontId::Body, bannerText_, gfx::Rect(bannerR_.left + 14.f, bannerR_.top + 9.f, textRight, bannerR_.bottom),
              theme::kTextDim);

    if (showElevate_) {
        const bool hot = hover_ == kIdElevate;
        gfx::FillRound(g_, elevateBtnR_, 8.f, theme::kAccent, hot ? 0.34f : 0.22f);
        gfx::StrokeRound(g_, elevateBtnR_, 8.f, theme::kAccent, 0.6f);
        gfx::TextCenter(g_, FontId::BodySm, L"以管理员身份重启", elevateBtnR_, theme::kText);
    } else if (showFileBanner_) {
        const bool hot = hover_ == kIdCloseFile;
        gfx::FillRound(g_, closeFileBtnR_, 8.f, theme::kAccent, hot ? 0.34f : 0.22f);
        gfx::StrokeRound(g_, closeFileBtnR_, 8.f, theme::kAccent, 0.6f);
        gfx::TextCenter(g_, FontId::BodySm, L"关闭文件", closeFileBtnR_, theme::kText);
    }
}

void MainWindow::openFile(const std::wstring& path) {
    app_.loadFile(path);
    summaryBanner_.clear();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::drawReplayBar() {
    if (replayBarR_.right <= replayBarR_.left) return;
    gfx::FillRound(g_, replayBarR_, 10.f, theme::kCard, 0.6f);
    gfx::StrokeRound(g_, replayBarR_, 10.f, theme::kBorder);
    const bool playing = app_.replayPlaying();
    const bool hotPlay = hover_ == kIdReplayPlay;
    gfx::FillRound(g_, replayPlayR_, 8.f, theme::kAccent, playing ? (hotPlay ? 0.44f : 0.30f) : (hotPlay ? 0.26f : 0.16f));
    gfx::TextCenter(g_, FontId::BodySm, playing ? L"⏸" : L"▶", replayPlayR_, theme::kText);

    const float midY = (replayTrackR_.top + replayTrackR_.bottom) * 0.5f;
    const float trackW = replayTrackR_.right - replayTrackR_.left;
    gfx::FillRound(g_, gfx::Rect(replayTrackR_.left, midY - 2.f, replayTrackR_.right, midY + 2.f), 2.f, theme::kBorder,
                   0.9f);
    const double frac = app_.replayProgress();
    const float px = replayTrackR_.left + trackW * static_cast<float>(frac);
    if (px > replayTrackR_.left) {
        gfx::FillRound(g_, gfx::Rect(replayTrackR_.left, midY - 2.f, px, midY + 2.f), 2.f, theme::kAccent);
    }
    gfx::FillCircle(g_, px, midY, 5.f, theme::kAccent);

    wchar_t timeBuf[64];
    std::swprintf(timeBuf, 64, L"%.1fs / %.1fs", app_.replayElapsed(), app_.replayDuration());
    gfx::TextRight(g_, FontId::Mono, timeBuf, replayTimeR_, theme::kTextDim);

    const bool hotSpeed = hover_ == kIdReplaySpeed;
    gfx::FillRound(g_, speedR_, 8.f, theme::kCardHover, hotSpeed ? 1.f : 0.75f);
    gfx::StrokeRound(g_, speedR_, 8.f, theme::kBorder);
    wchar_t speedBuf[16];
    std::swprintf(speedBuf, 16, L"%.4gx", static_cast<double>(app_.replaySpeed()));
    gfx::TextCenter(g_, FontId::BodySm, speedBuf, speedR_, theme::kText);
}

namespace {

std::wstring EndpointText(const IpAddr& ip, uint16_t port) {
    return IpText(ip) + L":" + std::to_wstring(port);
}

}  // namespace

void MainWindow::exportSummary(const std::wstring& reason) {
    SummaryInput in;
    in.mode = app_.mode() == CaptureMode::File ? L"file"
              : (app_.mode() == CaptureMode::Counter ? L"counter" : L"live");
    const Adapter* ad = app_.currentAdapter();
    if (ad) in.adapter = ad->name;
    in.filter = app_.bpf();
    in.durationSec = liveStartMs_ ? static_cast<double>(GetTickCount64() - liveStartMs_) / 1000.0 : 0.0;
    in.packets = snap_.frames;
    in.upBytes = snap_.upBytes;
    in.downBytes = snap_.downBytes;
    in.bytes = snap_.upBytes + snap_.downBytes;
    in.tcp = snap_.protoFrames[0];
    in.udp = snap_.protoFrames[1];
    in.other = snap_.protoFrames[2];
    for (const AppInfo& a : apps_) {
        if (in.topApps.size() >= 8) break;
        if (a.pid == 0) continue;
        in.topApps.push_back(SummaryApp{a.name.empty() ? L"未归属进程" : a.name, a.packets, a.bytes});
    }
    std::vector<SessionRow> rows = app_.sessions().snapshot();
    std::sort(rows.begin(), rows.end(),
              [](const SessionRow& a, const SessionRow& b) { return a.bytes > b.bytes; });
    for (size_t i = 0; i < rows.size() && in.topSessions.size() < 10; ++i) {
        in.topSessions.push_back(SummarySession{EndpointText(rows[i].ipA, rows[i].portA),
                                                EndpointText(rows[i].ipB, rows[i].portB), ProtoText(rows[i].proto),
                                                rows[i].packets, rows[i].bytes});
    }
    std::wstring path;
    std::wstring err;
    if (WriteSummaryWithFallback(in, path, err)) {
        summaryBanner_ = L"已自动停止（" + reason + L"）· 摘要已保存：" + path;
        LogLine(L"autostop: saved " + path + L" reason=" + reason);
    } else {
        summaryBanner_ = L"已自动停止（" + reason + L"）· 摘要保存失败：" + err;
        LogLine(L"autostop: failed " + err);
    }
}

void MainWindow::drawCards() {
    struct CardSpec {
        const wchar_t* label;
        std::wstring text;
        uint32_t accent;
        const wchar_t* glyph;
    };
    CardSpec cards[4];
    if (app_.fileMode()) {
        const FileSummary fs = app_.fileSummary();
        cards[0] = {L"总包数", std::to_wstring(fs.packets), theme::kAccent, L"#"};
        cards[1] = {L"总字节", FormatBytes(fs.bytes), theme::kDown, L"Σ"};
        cards[2] = {L"TCP 报文", std::to_wstring(fs.tcp), theme::kDown, L"T"};
        cards[3] = {L"UDP 报文", std::to_wstring(fs.udp), theme::kUp, L"U"};
    } else {
        cards[0] = {L"上行速率", FormatRate(dispUp_), theme::kUp, L"↑"};
        cards[1] = {L"下行速率", FormatRate(dispDown_), theme::kDown, L"↓"};
        cards[2] = {L"上行累计", FormatBytes(snap_.upBytes), theme::kUp, L"Σ"};
        cards[3] = {L"下行累计", FormatBytes(snap_.downBytes), theme::kDown, L"Σ"};
    }

    const float gap = theme::kGap;
    const float cw = (cardsR_.right - cardsR_.left - gap * 3.f) / 4.f;
    for (int i = 0; i < 4; ++i) {
        D2D1_RECT_F card = gfx::Rect(cardsR_.left + i * (cw + gap), cardsR_.top, cardsR_.left + i * (cw + gap) + cw,
                                      cardsR_.bottom);
        gfx::FillRound(g_, card, theme::kRadius, theme::kCard, 0.96f);
        gfx::StrokeRound(g_, card, theme::kRadius, theme::kBorderSoft);

        D2D1_RECT_F chip = gfx::Rect(card.left + 14.f, card.top + 14.f, card.left + 40.f, card.top + 40.f);
        gfx::FillRound(g_, chip, 8.f, cards[i].accent, 0.16f);
        gfx::TextCenter(g_, FontId::NumSm, cards[i].glyph, chip, cards[i].accent);

        gfx::Text(g_, FontId::Label, cards[i].label,
                  gfx::Rect(card.left + 50.f, card.top + 17.f, card.right - 12.f, card.top + 35.f), theme::kTextDim);

        std::wstring value;
        std::wstring unit;
        SplitValue(cards[i].text, value, unit);
        const D2D1_RECT_F valueRect = gfx::Rect(card.left + 16.f, card.top + 46.f, card.right - 12.f, card.bottom - 10.f);
        gfx::Text(g_, FontId::Num, value, valueRect, theme::kText);
        const float vw = gfx::TextWidth(g_, FontId::Num, value);
        if (!unit.empty()) {
            gfx::Text(g_, FontId::Label, unit,
                      gfx::Rect(valueRect.left + vw + 6.f, card.bottom - 30.f, card.right - 8.f, card.bottom - 14.f),
                      theme::kTextFaint);
        }
    }
}

void MainWindow::drawChart() {
    gfx::FillRound(g_, chartR_, theme::kRadius, theme::kCard, 0.96f);
    gfx::StrokeRound(g_, chartR_, theme::kRadius, theme::kBorderSoft);

    if (app_.fileMode()) {
        const FileSummary fs = app_.fileSummary();
        gfx::Text(g_, FontId::H2, L"离线文件",
                  gfx::Rect(chartR_.left + 18.f, chartR_.top + 12.f, chartR_.left + 160.f, chartR_.top + 34.f), theme::kText);
        wchar_t spanBuf[64];
        if (fs.lastTs > fs.firstTs) {
            std::swprintf(spanBuf, 64, L"跨度 %.3f s", static_cast<double>(fs.lastTs - fs.firstTs) / 1e6);
        } else {
            std::swprintf(spanBuf, 64, L"无时间跨度");
        }
        const std::wstring spanText = spanBuf;
        gfx::Text(g_, FontId::BodySm, spanText,
                  gfx::Rect(chartR_.left + 96.f, chartR_.top + 15.f, chartR_.left + 320.f, chartR_.top + 34.f),
                  theme::kTextFaint);
        const std::wstring hint = app_.fileLoading()
                                      ? L"正在解析文件…"
                                      : (app_.fileError().empty() ? L"文件模式 · 不显示实时速率曲线"
                                                                  : L"解析失败：" + app_.fileError());
        gfx::TextCenter(g_, FontId::H2, hint,
                        gfx::Rect(chartR_.left + 12.f, chartR_.top + 44.f, chartR_.right - 12.f, chartR_.bottom - 12.f),
                        theme::kTextFaint);
        chartPlotR_ = gfx::Rect(0, 0, 0, 0);
        chartHoverIdx_ = -1;
        return;
    }

    gfx::Text(g_, FontId::H2, L"实时流量", gfx::Rect(chartR_.left + 18.f, chartR_.top + 12.f, chartR_.left + 200.f, chartR_.top + 34.f),
              theme::kText);
    const std::wstring spanLabel = L"最近 " + std::to_wstring(chartSpan_ / 2) + L" 秒（滚轮缩放）";
    gfx::Text(g_, FontId::BodySm, spanLabel, gfx::Rect(chartR_.left + 88.f, chartR_.top + 15.f, chartR_.left + 300.f, chartR_.top + 34.f),
              theme::kTextFaint);

    float lx = chartR_.right - 176.f;
    gfx::FillCircle(g_, lx, chartR_.top + 24.f, 3.6f, theme::kUp);
    gfx::Text(g_, FontId::BodySm, L"上行", gfx::Rect(lx + 9.f, chartR_.top + 16.f, lx + 56.f, chartR_.top + 34.f), theme::kTextDim);
    gfx::FillCircle(g_, lx + 58.f, chartR_.top + 24.f, 3.6f, theme::kDown);
    gfx::Text(g_, FontId::BodySm, L"下行", gfx::Rect(lx + 67.f, chartR_.top + 16.f, lx + 120.f, chartR_.top + 34.f), theme::kTextDim);

    const D2D1_RECT_F plotArea = gfx::Rect(chartR_.left + 12.f, chartR_.top + 44.f, chartR_.right - 12.f, chartR_.bottom - 8.f);
    const int totalSamples = static_cast<int>(snap_.upHistory.size());
    int spanSamples = std::min(chartSpan_, totalSamples);
    if (spanSamples < 2) spanSamples = totalSamples;
    std::vector<float> upSlice;
    std::vector<float> downSlice;
    if (spanSamples >= 2) {
        const int start = totalSamples - spanSamples;
        upSlice.assign(snap_.upHistory.begin() + start, snap_.upHistory.end());
        downSlice.assign(snap_.downHistory.begin() + start, snap_.downHistory.end());
    }
    chart_.draw(g_, plotArea, upSlice, downSlice, chartHoverX_, app_.state() == CaptureState::Capturing, &chartPlotR_,
                &chartHoverIdx_);

    float selLo = chartSelLo_;
    float selHi = chartSelHi_;
    if (chartDrag_ && chartPlotR_.right > chartPlotR_.left) {
        const float a = std::min(chartDragStartX_, chartDragCurX_);
        const float b = std::max(chartDragStartX_, chartDragCurX_);
        selLo = (a - chartPlotR_.left) / (chartPlotR_.right - chartPlotR_.left);
        selHi = (b - chartPlotR_.left) / (chartPlotR_.right - chartPlotR_.left);
    }
    if (selLo >= 0.f && selHi > selLo && chartPlotR_.right > chartPlotR_.left) {
        selLo = std::max(0.f, std::min(1.f, selLo));
        selHi = std::max(0.f, std::min(1.f, selHi));
        const float x1 = chartPlotR_.left + (chartPlotR_.right - chartPlotR_.left) * selLo;
        const float x2 = chartPlotR_.left + (chartPlotR_.right - chartPlotR_.left) * selHi;
        gfx::FillRect(g_, gfx::Rect(x1, chartPlotR_.top, x2, chartPlotR_.bottom), theme::kAccent, 0.14f);
        gfx::FillRect(g_, gfx::Rect(x1, chartPlotR_.top, x1 + 1.f, chartPlotR_.bottom), theme::kAccent, 0.85f);
        gfx::FillRect(g_, gfx::Rect(x2 - 1.f, chartPlotR_.top, x2, chartPlotR_.bottom), theme::kAccent, 0.85f);
    }
    if (!chartSelInfo_.empty()) {
        const D2D1_RECT_F infoR = gfx::Rect(chartPlotR_.right - 300.f, chartPlotR_.top + 6.f, chartPlotR_.right - 8.f,
                                            chartPlotR_.top + 26.f);
        gfx::FillRound(g_, infoR, 6.f, theme::kCardTop, 0.92f);
        gfx::TextRight(g_, FontId::BodySm, chartSelInfo_, infoR, theme::kAccent);
    }
}

void MainWindow::drawBottom() {
    // ---- recent frames ----
    gfx::FillRound(g_, listR_, theme::kRadius, theme::kCard, 0.96f);
    gfx::StrokeRound(g_, listR_, theme::kRadius, theme::kBorderSoft);

    gfx::Text(g_, FontId::H2, L"最近报文", gfx::Rect(listR_.left + 18.f, listR_.top + 10.f, listR_.left + 140.f, listR_.top + 30.f),
              theme::kText);
    const CaptureMode cm = app_.mode();
    const bool pcapMode = cm == CaptureMode::Pcap;
    const bool fileMode = cm == CaptureMode::File;
    const wchar_t* srcLabel = fileMode ? L"离线文件" : (pcapMode ? L"逐包抓包" : L"计数器模式");
    gfx::TextRight(g_, FontId::BodySm, srcLabel,
                   gfx::Rect(listR_.right - 120.f, listR_.top + 12.f, listR_.right - 16.f, listR_.top + 30.f),
                   fileMode ? theme::kAccent : (pcapMode ? theme::kOk : theme::kTextFaint));

    const float x0 = listR_.left + 16.f;
    const float right = listR_.right - 16.f;
    float headerY = listR_.top + 36.f;
    const uint32_t dim = theme::kTextFaint;

    const float timeW = 74.f;
    const float dirW = 22.f;
    const float protoW = 46.f;
    const float lenW = 54.f;
    const float colW = (right - x0 - timeW - dirW - protoW - lenW) * 0.5f;

    const float cTime = x0;
    const float cDir = cTime + timeW;
    const float cSrc = cDir + dirW;
    const float cDst = cSrc + colW;
    const float cProto = cDst + colW;
    const float cLen = right;

    gfx::Text(g_, FontId::Label, L"时间", gfx::Rect(cTime, headerY, cDir, headerY + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"源地址", gfx::Rect(cSrc, headerY, cDst, headerY + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"目的地址", gfx::Rect(cDst, headerY, cProto, headerY + 16.f), dim);
    gfx::Text(g_, FontId::Label, L"协议", gfx::Rect(cProto, headerY, cLen - 10.f, headerY + 16.f), dim);
    gfx::TextRight(g_, FontId::Label, L"长度", gfx::Rect(cLen - 50.f, headerY, cLen, headerY + 16.f), dim);

    float rowY = headerY + 22.f;
    const float rowH = 19.f;
    const int maxRows = static_cast<int>((listR_.bottom - rowY - 8.f) / rowH);

    if (fileMode) {
        gfx::Text(g_, FontId::BodySm, L"文件模式：逐包列表请点顶栏「历史报文」",
                  gfx::Rect(x0, rowY + 8.f, right, rowY + 30.f), theme::kTextFaint);
    } else if (!pcapMode) {
        gfx::Text(g_, FontId::BodySm, L"计数器模式只能看到速率，提权后可显示每个报文",
                  gfx::Rect(x0, rowY + 8.f, right, rowY + 30.f), theme::kTextFaint);
    } else if (snap_.frames0.empty()) {
        gfx::Text(g_, FontId::BodySm, L"等待报文…", gfx::Rect(x0, rowY + 8.f, right, rowY + 30.f), theme::kTextFaint);
    } else {
        for (int i = 0; i < maxRows && i < static_cast<int>(snap_.frames0.size()); ++i) {
            const FrameRow& row = snap_.frames0[static_cast<size_t>(i)];
            const float y = rowY + i * rowH;
            const float a = 1.f - static_cast<float>(i) / std::max(1.f, static_cast<float>(maxRows)) * 0.55f;
            gfx::Text(g_, FontId::Mono, row.time, gfx::Rect(cTime, y, cDir, y + rowH), theme::kTextDim, a);
            gfx::TextCenter(g_, FontId::BodySm, row.outbound ? L"↑" : L"↓", gfx::Rect(cDir - 4.f, y, cDir + 16.f, y + rowH),
                            row.outbound ? theme::kUp : theme::kDown, a);

            std::wstring src = WidenUtf8(row.src);
            if (row.proto == 6 || row.proto == 17) {
                src += L":" + std::to_wstring(row.sport);
            }
            std::wstring dst = WidenUtf8(row.dst);
            if (row.proto == 6 || row.proto == 17) {
                dst += L":" + std::to_wstring(row.dport);
            }
            gfx::Text(g_, FontId::Mono, src, gfx::Rect(cSrc, y, cDst - 6.f, y + rowH), theme::kText, a);
            gfx::Text(g_, FontId::Mono, dst, gfx::Rect(cDst, y, cProto - 6.f, y + rowH), theme::kText, a);

            const wchar_t* proto = row.proto == 6 ? L"TCP" : (row.proto == 17 ? L"UDP" : L"其他");
            const uint32_t protoColor = row.proto == 6 ? theme::kAccent : (row.proto == 17 ? theme::kDown : theme::kTextDim);
            gfx::Text(g_, FontId::BodySm, proto, gfx::Rect(cProto, y, cLen - 10.f, y + rowH), protoColor, a);
            gfx::TextRight(g_, FontId::Mono, std::to_wstring(row.len), gfx::Rect(cLen - 50.f, y, cLen, y + rowH),
                           theme::kTextDim, a);
        }
    }

    // ---- protocol composition ----
    gfx::FillRound(g_, protoR_, theme::kRadius, theme::kCard, 0.96f);
    gfx::StrokeRound(g_, protoR_, theme::kRadius, theme::kBorderSoft);
    gfx::Text(g_, FontId::H2, L"协议构成", gfx::Rect(protoR_.left + 18.f, protoR_.top + 10.f, protoR_.left + 140.f, protoR_.top + 30.f),
              theme::kText);

    uint64_t total = snap_.protoBytes[0] + snap_.protoBytes[1] + snap_.protoBytes[2];
    struct ProtoRow {
        const wchar_t* name;
        uint64_t bytes;
        uint32_t color;
    };
    const ProtoRow rows[3] = {
        {L"TCP", snap_.protoBytes[0], theme::kAccent},
        {L"UDP", snap_.protoBytes[1], theme::kDown},
        {L"其他", snap_.protoBytes[2], theme::kTextDim},
    };

    float y = protoR_.top + 40.f;
    const float barLeft = protoR_.left + 66.f;
    const float barRight = protoR_.right - 96.f;
    for (int i = 0; i < 3; ++i) {
        const float pct = total > 0 ? static_cast<float>(rows[i].bytes) / static_cast<float>(total) : 0.f;
        gfx::Text(g_, FontId::BodySm, rows[i].name, gfx::Rect(protoR_.left + 18.f, y + 1.f, protoR_.left + 60.f, y + 17.f),
                  theme::kTextDim);
        gfx::FillRound(g_, gfx::Rect(barLeft, y + 5.f, barRight, y + 12.f), 3.5f,
                       theme::isLight() ? 0xE4EAF2u : 0x222A34u);
        const float filled = (barRight - barLeft) * pct;
        if (filled > 2.f) {
            gfx::FillRound(g_, gfx::Rect(barLeft, y + 5.f, barLeft + filled, y + 12.f), 3.5f, rows[i].color, 0.9f);
        }
        gfx::TextRight(g_, FontId::Label, total > 0 ? FormatBytes(rows[i].bytes) : L"-",
                       gfx::Rect(barRight + 6.f, y - 2.f, protoR_.right - 18.f, y + 14.f), theme::kTextDim);
        y += 28.f;
    }

    gfx::Text(g_, FontId::Label, total > 0 ? L"共 " + FormatBytes(total) : L"尚未采集到数据",
              gfx::Rect(protoR_.left + 18.f, protoR_.bottom - 26.f, protoR_.right - 18.f, protoR_.bottom - 8.f),
              theme::kTextFaint);
}

void MainWindow::drawStatus() {
    const float y = statusR_.top + 4.f;
    gfx::FillRect(g_, gfx::Rect(statusR_.left, statusR_.top, statusR_.right, statusR_.top + 1.f), theme::kBorder, 0.6f);

    std::wstring left = L"数据源：";
    switch (app_.mode()) {
        case CaptureMode::Pcap: left += L"Npcap 报文抓包"; break;
        case CaptureMode::Counter: left += L"系统接口计数器"; break;
        default: left += L"未连接"; break;
    }
    if (const Adapter* ad = app_.currentAdapter()) left += L" · " + ad->name;
    left += L" · 帧 " + FormatCount(snap_.frames) + L" · 丢弃 " + FormatCount(snap_.dropped);

    const std::wstring err = app_.lastError();
    if (!err.empty() && app_.state() == CaptureState::Idle) {
        left += L" · " + err;
    }
    gfx::Text(g_, FontId::BodySm, left, gfx::Rect(statusR_.left, y, statusR_.right - 280.f, statusR_.bottom),
              theme::kTextFaint);
    gfx::TextRight(g_, FontId::BodySm, L"PacketLens 1.3 · Direct2D · 30–60 fps",
                   gfx::Rect(statusR_.right - 280.f, y, statusR_.right, statusR_.bottom), theme::kTextFaint);
}

void MainWindow::drawComboPopup() {
    const auto& list = app_.adapters();
    gfx::FillRound(g_, comboPopupR_, 10.f, 0x121820, 0.98f);
    gfx::StrokeRound(g_, comboPopupR_, 10.f, theme::kBorder);

    const int count = static_cast<int>(list.size());
    for (int i = 0; i < count; ++i) {
        const float itemTop = comboPopupR_.top + 6.f + i * 30.f;
        if (itemTop + 30.f > comboPopupR_.bottom) break;
        const D2D1_RECT_F item = gfx::Rect(comboPopupR_.left + 6.f, itemTop, comboPopupR_.right - 6.f, itemTop + 28.f);
        const bool selected = i == app_.selected();
        const bool hot = i == comboHover_;
        if (hot) gfx::FillRound(g_, item, 7.f, theme::kCardHover);
        else if (selected) gfx::FillRound(g_, item, 7.f, theme::kAccent, 0.12f);

        std::wstring text = list[static_cast<size_t>(i)].name + L"  " + list[static_cast<size_t>(i)].ipText;
        gfx::Text(g_, FontId::BodySm, text, gfx::Rect(item.left + 10.f, item.top + 6.f, item.right - 8.f, item.bottom),
                  selected ? theme::kText : theme::kTextDim);
    }
}

void MainWindow::drawAppRow() {
    if (appRowR_.right <= appRowR_.left) return;

    gfx::FillRound(g_, appRowR_, 10.f, theme::kCard, 0.55f);
    gfx::StrokeRound(g_, appRowR_, 10.f, theme::kBorder);

    gfx::Text(g_, FontId::BodySm, L"应用", gfx::Rect(appRowR_.left + 14.f, appRowR_.top + 7.f, appBtnR_.left - 6.f, appRowR_.bottom),
              theme::kTextDim);

    const uint32_t filterPid = app_.appFilterPid();
    std::wstring label = L"全部应用";
    if (filterPid != 0) {
        label = L"PID " + std::to_wstring(filterPid);
        for (const AppInfo& info : apps_) {
            if (info.pid == filterPid) {
                if (info.pid == 0) label = L"未归属进程";
                else if (!info.name.empty()) label = info.name;
                break;
            }
        }
    }
    const bool active = filterPid != 0;
    gfx::FillRound(g_, appBtnR_, 8.f, active ? theme::kAccent : theme::kCardHover, active ? 0.20f : 0.75f);
    gfx::StrokeRound(g_, appBtnR_, 8.f, active ? theme::kAccent : theme::kBorder);
    gfx::Text(g_, FontId::BodySm, label + L"  ▾",
              gfx::Rect(appBtnR_.left + 12.f, appBtnR_.top + 5.f, appBtnR_.right - 10.f, appBtnR_.bottom),
              active ? theme::kText : theme::kTextDim);

    if (active) {
        gfx::FillRound(g_, appClearR_, 8.f, theme::kCardHover);
        gfx::StrokeRound(g_, appClearR_, 8.f, theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, L"清除", appClearR_, theme::kTextDim);
    }

    if (bpfBtnR_.right > bpfBtnR_.left) {
        const std::wstring expr = app_.bpf();
        const bool on = !expr.empty();
        gfx::FillRound(g_, bpfBtnR_, 8.f, on ? theme::kAccent : theme::kCardHover, on ? 0.20f : 0.75f);
        gfx::StrokeRound(g_, bpfBtnR_, 8.f, on ? theme::kAccent : theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, on ? L"内核过滤 · 生效" : L"内核过滤", bpfBtnR_,
                        on ? theme::kAccent : theme::kTextDim);
    }

    if (autoStopR_.right > autoStopR_.left) {
        static const wchar_t* kLabels[5] = {L"自动停止：关", L"自动停止：1 分钟", L"自动停止：5 分钟",
                                             L"自动停止：100 MB", L"自动停止：500 MB"};
        const bool on = autoStopMode_ != 0;
        gfx::FillRound(g_, autoStopR_, 8.f, on ? theme::kUp : theme::kCardHover, on ? 0.18f : 0.75f);
        gfx::StrokeRound(g_, autoStopR_, 8.f, on ? theme::kUpDim : theme::kBorder);
        gfx::TextCenter(g_, FontId::BodySm, kLabels[autoStopMode_], autoStopR_,
                        on ? theme::kUp : theme::kTextDim);
    }

    const std::wstring hint = app_.bpf().empty()
                                  ? std::wstring(L"只显示所选进程的报文，抓包本身仍接收全部")
                                  : std::wstring(L"内核过滤：") + app_.bpf();
    gfx::TextRight(g_, FontId::BodySm, hint,
                   gfx::Rect(autoStopR_.right + 12.f, appRowR_.top + 7.f, appRowR_.right - 12.f, appRowR_.bottom),
                   theme::kTextFaint);
}

void MainWindow::applyBpf() {
    std::wstring err;
    if (!app_.validateBpf(bpfInput_, err)) {
        bpfError_ = err.empty() ? std::wstring(L"表达式无效") : err;
        LogLine(L"bpf: invalid -> " + bpfError_);
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    app_.setBpf(bpfInput_);
    bpfOpen_ = false;
    bpfError_.clear();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::drawBpfPanel() {
    if (bpfPanelR_.right <= bpfPanelR_.left) return;
    gfx::FillRound(g_, bpfPanelR_, 10.f, theme::kCard, 0.98f);
    gfx::StrokeRound(g_, bpfPanelR_, 10.f, theme::kAccent);
    gfx::Text(g_, FontId::BodySm, L"内核级过滤（BPF）：报文在网卡驱动层被丢弃，用户态收不到",
              gfx::Rect(bpfPanelR_.left + 14.f, bpfPanelR_.top + 8.f, bpfPanelR_.right - 14.f, bpfPanelR_.top + 26.f),
              theme::kTextDim);
    const D2D1_RECT_F box = gfx::Rect(bpfPanelR_.left + 14.f, bpfPanelR_.top + 30.f, bpfPanelR_.right - 14.f,
                                      bpfPanelR_.top + 56.f);
    gfx::FillRound(g_, box, 8.f, theme::kBgBottom, 0.92f);
    gfx::StrokeRound(g_, box, 8.f, bpfError_.empty() ? theme::kBorder : theme::kDown);
    const std::wstring shown = bpfInput_.empty() ? std::wstring(L"tcp port 443") : bpfInput_;
    gfx::Text(g_, FontId::Mono, shown + L"▌",
              gfx::Rect(box.left + 10.f, box.top + 6.f, box.right - 10.f, box.bottom),
              bpfInput_.empty() ? theme::kTextFaint : theme::kText);
    const std::wstring line = !bpfError_.empty()
                                  ? std::wstring(L"✕ ") + bpfError_
                                  : std::wstring(L"回车应用 · Esc 取消 · 清空后应用 = 关闭内核过滤");
    gfx::Text(g_, FontId::BodySm, line,
              gfx::Rect(bpfPanelR_.left + 14.f, box.bottom + 6.f, bpfPanelR_.right - 14.f, box.bottom + 24.f),
              bpfError_.empty() ? theme::kTextFaint : theme::kDown);
    gfx::FillRound(g_, bpfOkR_, 8.f, theme::kAccent, 0.85f);
    gfx::TextCenter(g_, FontId::BodySm, L"应用", bpfOkR_, theme::kBgTop);
    gfx::FillRound(g_, bpfCancelR_, 8.f, theme::kCardHover);
    gfx::StrokeRound(g_, bpfCancelR_, 8.f, theme::kBorder);
    gfx::TextCenter(g_, FontId::BodySm, L"关闭", bpfCancelR_, theme::kTextDim);
}

void MainWindow::drawAppPopup() {
    gfx::FillRound(g_, appPopupR_, 10.f, 0x121820, 0.98f);
    gfx::StrokeRound(g_, appPopupR_, 10.f, theme::kBorder);

    const uint32_t filterPid = app_.appFilterPid();
    const int items = static_cast<int>(apps_.size()) + 1;
    for (int i = 0; i < items; ++i) {
        const float itemTop = appPopupR_.top + 5.f + i * 28.f;
        if (itemTop + 26.f > appPopupR_.bottom) break;
        const D2D1_RECT_F item =
            gfx::Rect(appPopupR_.left + 6.f, itemTop, appPopupR_.right - 6.f, itemTop + 26.f);
        const bool selected =
            (i == 0) ? (filterPid == 0)
                     : (apps_[static_cast<size_t>(i - 1)].pid == filterPid);
        if (selected) gfx::FillRound(g_, item, 7.f, theme::kAccent, 0.16f);

        std::wstring text;
        if (i == 0) {
            text = L"全部应用";
        } else {
            const AppInfo& in = apps_[static_cast<size_t>(i - 1)];
            std::wstring name;
            if (in.pid == 0) name = L"未归属进程（系统 / 未知）";
            else if (in.name.empty()) name = L"PID " + std::to_wstring(in.pid);
            else name = in.name;
            text = name + L"  ·  " + std::to_wstring(in.packets) + L" 包  ·  " + FormatBytes(in.bytes);
        }
        gfx::Text(g_, FontId::BodySm, text,
                  gfx::Rect(item.left + 10.f, item.top + 5.f, item.right - 6.f, item.bottom),
                  selected ? theme::kText : theme::kTextDim);
    }

    if (apps_.empty()) {
        gfx::Text(g_, FontId::BodySm, L"还没有可归属到进程的报文，稍等几秒",
                  gfx::Rect(appPopupR_.left + 12.f, appPopupR_.top + 33.f, appPopupR_.right - 10.f, appPopupR_.bottom),
                  theme::kTextFaint);
    }
}

}  // namespace pl
