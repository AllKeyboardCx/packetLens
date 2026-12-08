#include "Addr.h"

#include <cstdio>

namespace pl {

namespace {

std::wstring V4Text(const IpAddr& ip) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%u.%u.%u.%u", ip.b[0], ip.b[1], ip.b[2], ip.b[3]);
    return buf;
}

}  // namespace

std::string IpTextAscii(const IpAddr& ip) {
    if (!ip.v6) {
        char buf[32];
        std::snprintf(buf, 32, "%u.%u.%u.%u", ip.b[0], ip.b[1], ip.b[2], ip.b[3]);
        return buf;
    }
    const std::wstring wide = IpText(ip);
    std::string out;
    out.reserve(wide.size());
    for (wchar_t ch : wide) out.push_back(static_cast<char>(ch));
    return out;
}

std::wstring IpText(const IpAddr& ip) {
    if (!ip.v6) return V4Text(ip);

    uint16_t g[8];
    for (int i = 0; i < 8; ++i) g[i] = static_cast<uint16_t>((ip.b[i * 2] << 8) | ip.b[i * 2 + 1]);

    // longest run of zero groups (RFC 5952 compression, at least two groups)
    int bestStart = -1;
    int bestLen = 0;
    for (int i = 0; i < 8;) {
        if (g[i] != 0) {
            ++i;
            continue;
        }
        int j = i;
        while (j < 8 && g[j] == 0) ++j;
        if (j - i > bestLen) {
            bestStart = i;
            bestLen = j - i;
        }
        i = j;
    }
    if (bestLen < 2) bestStart = -1;

    wchar_t buf[64];
    int n = 0;
    for (int i = 0; i < 8; ++i) {
        if (bestStart >= 0 && i == bestStart) {
            n += std::swprintf(buf + n, 64 - n, L"::");
            i += bestLen - 1;
            continue;
        }
        if (n > 0 && buf[n - 1] != L':') n += std::swprintf(buf + n, 64 - n, L":");
        n += std::swprintf(buf + n, 64 - n, L"%x", g[i]);
    }
    return buf;
}

}  // namespace pl
