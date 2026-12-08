#pragma once
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <string>
#include <vector>

namespace pl {

template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ComPtr(ComPtr&& other) noexcept : p_(other.p_) { other.p_ = nullptr; }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) { reset(); p_ = other.p_; other.p_ = nullptr; }
        return *this;
    }
    ~ComPtr() { reset(); }

    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** put() { reset(); return &p_; }
    void reset() { if (p_) { p_->Release(); p_ = nullptr; } }

private:
    T* p_ = nullptr;
};

inline std::wstring WidenUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

inline std::wstring WidenAnsi(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = ::MultiByteToWideChar(CP_ACP, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_ACP, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

inline std::string NarrowUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

inline double QpcFrequency() {
    static double f = 0.0;
    if (f == 0.0) {
        LARGE_INTEGER li;
        ::QueryPerformanceFrequency(&li);
        f = static_cast<double>(li.QuadPart);
    }
    return f;
}

inline int64_t QpcNow() {
    LARGE_INTEGER li;
    ::QueryPerformanceCounter(&li);
    return li.QuadPart;
}

inline double QpcDelta(int64_t from, int64_t to) { return static_cast<double>(to - from) / QpcFrequency(); }

inline bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elev{};
    DWORD len = sizeof(elev);
    bool ok = ::GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &len) != FALSE;
    ::CloseHandle(token);
    return ok && elev.TokenIsElevated != 0;
}

// Relaunch the current executable elevated; returns true when the new process started.
inline bool RelaunchElevated(const std::wstring& args) {
    wchar_t path[MAX_PATH] = {};
    if (::GetModuleFileNameW(nullptr, path, MAX_PATH) == 0) return false;

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = path;
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!::ShellExecuteExW(&sei)) return false;
    if (sei.hProcess) ::CloseHandle(sei.hProcess);
    return true;
}

inline float WindowDpi(HWND hwnd) {
    typedef UINT(WINAPI * PfnGetDpiForWindow)(HWND);
    static PfnGetDpiForWindow pfn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
        if (user32) pfn = reinterpret_cast<PfnGetDpiForWindow>(::GetProcAddress(user32, "GetDpiForWindow"));
    }
    if (pfn && hwnd) {
        UINT d = pfn(hwnd);
        if (d > 0) return static_cast<float>(d);
    }
    HDC dc = ::GetDC(hwnd);
    int dpi = dc ? ::GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ::ReleaseDC(hwnd, dc);
    if (dpi <= 0) dpi = 96;
    return static_cast<float>(dpi);
}

}  // namespace pl
