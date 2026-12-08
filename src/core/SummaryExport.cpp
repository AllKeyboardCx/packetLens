#include "SummaryExport.h"

#include "Util.h"
#include <windows.h>
#include <shlobj.h>
#include <cstdio>

namespace pl {

namespace {

std::wstring Escape(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 8);
    for (wchar_t ch : s) {
        switch (ch) {
            case L'"': out += L"\\\""; break;
            case L'\\': out += L"\\\\"; break;
            case L'\n': out += L"\\n"; break;
            case L'\r': out += L"\\r"; break;
            case L'\t': out += L"\\t"; break;
            default:
                if (ch < 0x20) {
                    wchar_t buf[8];
                    std::swprintf(buf, 8, L"\\u%04X", static_cast<unsigned>(ch));
                    out += buf;
                } else {
                    out.push_back(ch);
                }
        }
    }
    return out;
}

std::wstring Stamp() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%04u%02u%02u-%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
                  st.wSecond);
    return buf;
}

}  // namespace

std::wstring DefaultSummaryPath() {
    wchar_t docs[MAX_PATH] = {};
    if (!::SHGetSpecialFolderPathW(nullptr, docs, CSIDL_PERSONAL, TRUE)) return L"";
    std::wstring dir = std::wstring(docs) + L"\\PacketLens";
    ::SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir + L"\\summary-" + Stamp() + L".json";
}

namespace {

std::wstring ExeDir() {
    wchar_t buf[MAX_PATH] = {};
    if (!::GetModuleFileNameW(nullptr, buf, MAX_PATH)) return L".";
    std::wstring p = buf;
    const size_t slash = p.find_last_of(L'\\');
    return slash == std::wstring::npos ? std::wstring(L".") : p.substr(0, slash);
}

}  // namespace

bool WriteSummaryJson(const std::wstring& path, const SummaryInput& in, std::wstring& err) {
    if (path.empty()) {
        err = L"摘要路径为空";
        return false;
    }
    std::wstring js;
    js += L"{\r\n";
    js += L"  \"tool\": \"PacketLens\",\r\n";
    js += L"  \"version\": \"1.1\",\r\n";
    js += L"  \"mode\": \"" + Escape(in.mode) + L"\",\r\n";
    js += L"  \"adapter\": \"" + Escape(in.adapter) + L"\",\r\n";
    js += L"  \"kernel_filter\": \"" + Escape(in.filter) + L"\",\r\n";
    wchar_t num[128];
    std::swprintf(num, 128, L"  \"duration_seconds\": %.3f,\r\n", in.durationSec);
    js += num;
    std::swprintf(num, 128, L"  \"packets\": %llu,\r\n", static_cast<unsigned long long>(in.packets));
    js += num;
    std::swprintf(num, 128, L"  \"bytes\": %llu,\r\n", static_cast<unsigned long long>(in.bytes));
    js += num;
    js += L"  \"direction\": { \"up_bytes\": " + std::to_wstring(in.upBytes) + L", \"down_bytes\": " +
          std::to_wstring(in.downBytes) + L" },\r\n";
    js += L"  \"protocols\": { \"tcp\": " + std::to_wstring(in.tcp) + L", \"udp\": " + std::to_wstring(in.udp) +
          L", \"other\": " + std::to_wstring(in.other) + L" },\r\n";

    js += L"  \"top_apps\": [";
    for (size_t i = 0; i < in.topApps.size(); ++i) {
        const SummaryApp& a = in.topApps[i];
        if (i) js += L", ";
        js += L"{ \"name\": \"" + Escape(a.name) + L"\", \"packets\": " + std::to_wstring(a.packets) +
              L", \"bytes\": " + std::to_wstring(a.bytes) + L" }";
    }
    js += L"],\r\n";

    js += L"  \"top_sessions\": [";
    for (size_t i = 0; i < in.topSessions.size(); ++i) {
        const SummarySession& s = in.topSessions[i];
        if (i) js += L", ";
        js += L"{ \"a\": \"" + Escape(s.a) + L"\", \"b\": \"" + Escape(s.b) + L"\", \"protocol\": \"" +
              Escape(s.proto) + L"\", \"packets\": " + std::to_wstring(s.packets) + L", \"bytes\": " +
              std::to_wstring(s.bytes) + L" }";
    }
    js += L"]\r\n";
    js += L"}\r\n";

    const std::string utf8 = NarrowUtf8(js);
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) {
        err = L"无法写入 " + path + L"（错误 " + std::to_wstring(::GetLastError()) + L"）";
        return false;
    }
    const size_t written = std::fwrite(utf8.data(), 1, utf8.size(), f);
    std::fclose(f);
    if (written != utf8.size()) {
        err = L"写入不完整";
        return false;
    }
    return true;
}

bool WriteSummaryWithFallback(const SummaryInput& in, std::wstring& outPath, std::wstring& err) {
    outPath.clear();
    const std::wstring primary = DefaultSummaryPath();
    std::wstring firstErr;
    if (!primary.empty() && WriteSummaryJson(primary, in, firstErr)) {
        outPath = primary;
        return true;
    }
    const std::wstring alt = ExeDir() + L"\\PacketLens-summary-" + Stamp() + L".json";
    std::wstring secondErr;
    if (WriteSummaryJson(alt, in, secondErr)) {
        outPath = alt;
        return true;
    }
    err = firstErr.empty() ? secondErr : (firstErr + L"；备用路径也失败：" + secondErr);
    return false;
}

}  // namespace pl
