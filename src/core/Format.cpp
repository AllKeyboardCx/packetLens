#include "Format.h"
#include <cstdio>

namespace pl {

std::wstring FormatBytes(uint64_t bytes) {
    const double b = static_cast<double>(bytes);
    wchar_t buf[64];
    if (b < 1024.0) {
        swprintf(buf, 64, L"%.0f B", b);
    } else if (b < 1024.0 * 1024.0) {
        swprintf(buf, 64, L"%.2f KB", b / 1024.0);
    } else if (b < 1024.0 * 1024.0 * 1024.0) {
        swprintf(buf, 64, L"%.2f MB", b / (1024.0 * 1024.0));
    } else {
        swprintf(buf, 64, L"%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
    }
    return std::wstring(buf);
}

std::wstring FormatRate(double bytesPerSec) {
    if (bytesPerSec < 0.0) bytesPerSec = 0.0;
    wchar_t buf[64];
    if (bytesPerSec < 1024.0) {
        swprintf(buf, 64, L"%.0f B/s", bytesPerSec);
    } else if (bytesPerSec < 1024.0 * 1024.0) {
        swprintf(buf, 64, L"%.1f KB/s", bytesPerSec / 1024.0);
    } else if (bytesPerSec < 1024.0 * 1024.0 * 1024.0) {
        swprintf(buf, 64, L"%.2f MB/s", bytesPerSec / (1024.0 * 1024.0));
    } else {
        swprintf(buf, 64, L"%.2f GB/s", bytesPerSec / (1024.0 * 1024.0 * 1024.0));
    }
    return std::wstring(buf);
}

std::wstring FormatCount(uint64_t v) {
    wchar_t raw[32];
    swprintf(raw, 32, L"%llu", static_cast<unsigned long long>(v));
    std::wstring s(raw);
    std::wstring out;
    int count = 0;
    for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
        out.insert(out.begin(), s[static_cast<size_t>(i)]);
        if (++count % 3 == 0 && i > 0) out.insert(out.begin(), L',');
    }
    return out;
}

std::wstring FormatClockMs(int64_t millisTotal) {
    int64_t ms = millisTotal % 1000;
    int64_t sec = (millisTotal / 1000) % 60;
    int64_t min = (millisTotal / 60000) % 60;
    int64_t hour = millisTotal / 3600000;
    wchar_t buf[32];
    swprintf(buf, 32, L"%02lld:%02lld:%02lld.%03lld", static_cast<long long>(hour), static_cast<long long>(min),
             static_cast<long long>(sec), static_cast<long long>(ms));
    return std::wstring(buf);
}

}  // namespace pl
