#include "Log.h"
#include "Util.h"
#include <windows.h>
#include <mutex>
#include <cstdio>

namespace pl {

namespace {
std::mutex g_logMutex;

std::wstring LogPath() {
    wchar_t exe[MAX_PATH] = {};
    ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path = exe;
    const size_t slash = path.find_last_of(L'\\');
    if (slash != std::wstring::npos) path.resize(slash + 1);
    return path + L"PacketLens.log";
}

void WriteLine(const std::wstring& text) {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    std::wstring line;
    wchar_t head[48];
    std::swprintf(head, 48, L"%02u:%02u:%02u.%03u [%5u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                  static_cast<unsigned>(::GetCurrentProcessId()));
    line = head + text + L"\r\n";

    const std::string utf8 = NarrowUtf8(line);
    const std::wstring path = LogPath();
    ::OutputDebugStringW(line.c_str());
    FILE* f = nullptr;
    if (::_wfopen_s(&f, path.c_str(), L"ab") == 0 && f) {
        std::fwrite(utf8.data(), 1, utf8.size(), f);
        std::fclose(f);
    }
}
}  // namespace

void LogLine(const std::wstring& text) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    WriteLine(text);
}

void LogLine(const std::string& text) { LogLine(WidenUtf8(text)); }

}  // namespace pl
