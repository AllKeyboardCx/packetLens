#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace pl {

// 16-byte address that is either IPv4 (first 4 bytes used) or IPv6.
struct IpAddr {
    uint8_t b[16] = {};
    bool v6 = false;

    static IpAddr V4(uint32_t host) {
        IpAddr a;
        a.b[0] = static_cast<uint8_t>((host >> 24) & 0xFF);
        a.b[1] = static_cast<uint8_t>((host >> 16) & 0xFF);
        a.b[2] = static_cast<uint8_t>((host >> 8) & 0xFF);
        a.b[3] = static_cast<uint8_t>(host & 0xFF);
        return a;
    }

    static IpAddr V6(const uint8_t* p) {
        IpAddr a;
        std::memcpy(a.b, p, 16);
        a.v6 = true;
        return a;
    }

    uint32_t v4() const {
        return (static_cast<uint32_t>(b[0]) << 24) | (static_cast<uint32_t>(b[1]) << 16) |
               (static_cast<uint32_t>(b[2]) << 8) | static_cast<uint32_t>(b[3]);
    }

    bool isZero() const {
        for (uint8_t x : b) {
            if (x) return false;
        }
        return true;
    }

    int compare(const IpAddr& o) const {
        if (v6 != o.v6) return v6 ? 1 : -1;
        const int n = v6 ? 16 : 4;
        for (int i = 0; i < n; ++i) {
            if (b[i] != o.b[i]) return b[i] < o.b[i] ? -1 : 1;
        }
        return 0;
    }

    bool operator==(const IpAddr& o) const { return compare(o) == 0; }
    bool operator!=(const IpAddr& o) const { return compare(o) != 0; }
    bool operator<(const IpAddr& o) const { return compare(o) < 0; }
};

// "192.168.1.5" or compressed "2001:db8::1".
std::wstring IpText(const IpAddr& ip);

// Same text as IpText, ASCII only (for FrameRow/CSV internals).
std::string IpTextAscii(const IpAddr& ip);

}  // namespace pl
