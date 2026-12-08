#include <windows.h>
#include <string>
#include "ui/MainWindow.h"

namespace {

// Per-monitor-v2 DPI awareness, resolved at runtime so the binary still runs on older systems.
void EnablePerMonitorDpi() {
    typedef BOOL(WINAPI * PfnSetDpiCtx)(HANDLE);
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    auto fn = reinterpret_cast<PfnSetDpiCtx>(::GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (fn) {
        const HANDLE perMonitorV2 = reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-4));
        if (fn(perMonitorV2)) return;
    }
    auto legacy = reinterpret_cast<BOOL(WINAPI*)()>(::GetProcAddress(user32, "SetProcessDPIAware"));
    if (legacy) legacy();
}

}  // namespace

namespace {

std::wstring FirstArg(LPWSTR cmdLine) {
    std::wstring arg = cmdLine ? cmdLine : L"";
    while (!arg.empty() && arg.front() == L' ') arg.erase(arg.begin());
    if (!arg.empty() && arg.front() == L'"') {
        const size_t end = arg.find(L'"', 1);
        arg = arg.substr(1, end == std::wstring::npos ? std::wstring::npos : end - 1);
    } else {
        const size_t sp = arg.find(L' ');
        if (sp != std::wstring::npos) arg = arg.substr(0, sp);
    }
    return arg;
}

bool LooksLikeCapture(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = path.substr(dot);
    for (wchar_t& ch : ext) ch = static_cast<wchar_t>(::towlower(ch));
    return ext == L".pcap" || ext == L".pcapng" || ext == L".cap";
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int nShowCmd) {
    EnablePerMonitorDpi();

    pl::MainWindow window;
    if (!window.create(hInst, nShowCmd)) return 1;
    const std::wstring arg = FirstArg(lpCmdLine);
    if (LooksLikeCapture(arg)) window.openFile(arg);

    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
