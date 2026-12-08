#include "FrameDetail.h"

#include <cstdio>

namespace pl {

namespace {

std::wstring Mac(const uint8_t* p) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%02X:%02X:%02X:%02X:%02X:%02X", p[0], p[1], p[2], p[3], p[4], p[5]);
    return buf;
}

std::wstring Hex(uint32_t v, int digits) {
    wchar_t buf[24];
    std::swprintf(buf, 24, L"0x%0*X", digits, v);
    return buf;
}

std::wstring Dec(uint32_t v) { return std::to_wstring(v); }

uint32_t Read16(const uint8_t* p) { return (static_cast<uint32_t>(p[0]) << 8) | p[1]; }
uint32_t Read32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

std::wstring TcpFlags(uint8_t f) {
    std::wstring out;
    if (f & 0x02) out += L"SYN ";
    if (f & 0x10) out += L"ACK ";
    if (f & 0x08) out += L"PSH ";
    if (f & 0x01) out += L"FIN ";
    if (f & 0x04) out += L"RST ";
    if (f & 0x20) out += L"URG ";
    if (out.empty()) out = L"none";
    if (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

}  // namespace

std::vector<FieldRow> DecodeFrameDetail(const uint8_t* data, uint32_t caplen) {
    std::vector<FieldRow> rows;
    if (!data || caplen < 14) {
        rows.push_back(FieldRow{0, L"帧", L"长度不足 14 字节"});
        return rows;
    }
    rows.push_back(FieldRow{0, L"以太网", std::wstring()});
    rows.push_back(FieldRow{1, L"目的 MAC", Mac(data)});
    rows.push_back(FieldRow{1, L"源 MAC", Mac(data + 6)});
    uint32_t type = Read16(data + 12);
    rows.push_back(FieldRow{1, L"类型", Hex(type, 4)});

    uint32_t off = 14;
    while ((type == 0x8100 || type == 0x88A8) && caplen >= off + 4) {
        const uint32_t tci = Read16(data + off);
        rows.push_back(FieldRow{0, L"802.1Q VLAN", L"VID " + Dec(tci & 0x0FFF)});
        type = Read16(data + off + 2);
        rows.push_back(FieldRow{1, L"内层类型", Hex(type, 4)});
        off += 4;
    }

    if (type == 0x86DD) {
        if (caplen < off + 40) {
            rows.push_back(FieldRow{0, L"IPv6", L"头部被截断"});
            return rows;
        }
        const uint8_t* ip6 = data + off;
        rows.push_back(FieldRow{0, L"IPv6", std::wstring()});
        rows.push_back(FieldRow{1, L"版本", Dec(ip6[0] >> 4)});
        rows.push_back(FieldRow{1, L"负载长度", Dec(Read16(ip6 + 4))});
        const uint32_t next = ip6[6];
        rows.push_back(FieldRow{1, L"下一头部", Dec(next)});
        rows.push_back(FieldRow{1, L"跳数限制", Dec(ip6[7])});
        rows.push_back(FieldRow{1, L"源地址", IpText(IpAddr::V6(ip6 + 8))});
        rows.push_back(FieldRow{1, L"目的地址", IpText(IpAddr::V6(ip6 + 24))});
        const uint32_t l4v6 = off + 40;
        if ((next == 6 || next == 17) && caplen >= l4v6 + 4) {
            const uint8_t* p = data + l4v6;
            rows.push_back(FieldRow{0, next == 6 ? L"TCP" : L"UDP", std::wstring()});
            rows.push_back(FieldRow{1, L"源端口", Dec(Read16(p))});
            rows.push_back(FieldRow{1, L"目的端口", Dec(Read16(p + 2))});
            if (next == 6 && caplen >= l4v6 + 20) {
                rows.push_back(FieldRow{1, L"序号", Dec(Read32(p + 4))});
                rows.push_back(FieldRow{1, L"标志", TcpFlags(p[13])});
                rows.push_back(FieldRow{1, L"窗口", Dec(Read16(p + 14))});
            } else if (next == 17 && caplen >= l4v6 + 8) {
                rows.push_back(FieldRow{1, L"长度", Dec(Read16(p + 4))});
            }
        }
        return rows;
    }
    if (type != 0x0800) {
        rows.push_back(FieldRow{0, L"载荷", L"非 IP 载荷（只解码以太网头）"});
        return rows;
    }
    if (caplen < off + 20) {
        rows.push_back(FieldRow{0, L"IPv4", L"头部被截断"});
        return rows;
    }
    const uint8_t* ip = data + off;
    const uint32_t ihl = static_cast<uint32_t>(ip[0] & 0x0F) * 4u;
    rows.push_back(FieldRow{0, L"IPv4", std::wstring()});
    rows.push_back(FieldRow{1, L"版本 / 头长", Dec(ip[0] >> 4) + L" / " + Dec(ihl) + L" 字节"});
    rows.push_back(FieldRow{1, L"总长度", Dec(Read16(ip + 2))});
    rows.push_back(FieldRow{1, L"标识 / 分片", Dec(Read16(ip + 4)) + L" / " + Hex(Read16(ip + 6), 4)});
    rows.push_back(FieldRow{1, L"TTL", Dec(ip[8])});
    const uint32_t proto = ip[9];
    rows.push_back(FieldRow{1, L"协议", Dec(proto)});
    rows.push_back(FieldRow{1, L"首部校验和", Hex(Read16(ip + 10), 4)});
    wchar_t src[24];
    wchar_t dst[24];
    std::swprintf(src, 24, L"%u.%u.%u.%u", ip[12], ip[13], ip[14], ip[15]);
    std::swprintf(dst, 24, L"%u.%u.%u.%u", ip[16], ip[17], ip[18], ip[19]);
    rows.push_back(FieldRow{1, L"源地址", src});
    rows.push_back(FieldRow{1, L"目的地址", dst});

    const uint32_t l4 = off + ihl;
    if (caplen >= l4 + 4 && (proto == 6 || proto == 17)) {
        const uint8_t* p = data + l4;
        rows.push_back(FieldRow{0, proto == 6 ? L"TCP" : L"UDP", std::wstring()});
        rows.push_back(FieldRow{1, L"源端口", Dec(Read16(p))});
        rows.push_back(FieldRow{1, L"目的端口", Dec(Read16(p + 2))});
        if (proto == 6 && caplen >= l4 + 20) {
            rows.push_back(FieldRow{1, L"序号", Dec(Read32(p + 4))});
            rows.push_back(FieldRow{1, L"确认号", Dec(Read32(p + 8))});
            rows.push_back(FieldRow{1, L"头长", Dec(static_cast<uint32_t>(p[12] >> 4) * 4u) + L" 字节"});
            rows.push_back(FieldRow{1, L"标志", TcpFlags(p[13])});
            rows.push_back(FieldRow{1, L"窗口", Dec(Read16(p + 14))});
            rows.push_back(FieldRow{1, L"校验和", Hex(Read16(p + 16), 4)});
        } else if (proto == 17 && caplen >= l4 + 8) {
            rows.push_back(FieldRow{1, L"长度", Dec(Read16(p + 4))});
            rows.push_back(FieldRow{1, L"校验和", Hex(Read16(p + 6), 4)});
        }
    }
    return rows;
}

std::wstring HexDump(const uint8_t* data, uint32_t caplen) {
    std::wstring out;
    const uint32_t limit = caplen > 512 ? 512 : caplen;
    for (uint32_t row = 0; row < limit; row += 16) {
        wchar_t line[128];
        int n = std::swprintf(line, 128, L"%04X  ", row);
        for (uint32_t i = 0; i < 16; ++i) {
            if (row + i < limit) std::swprintf(line + n, 128 - n, L"%02X ", data[row + i]);
            else std::swprintf(line + n, 128 - n, L"   ");
            n += 3;
        }
        std::swprintf(line + n, 128 - n, L" ");
        n += 1;
        for (uint32_t i = 0; i < 16 && row + i < limit; ++i) {
            const uint8_t c = data[row + i];
            line[n++] = (c >= 32 && c < 127) ? static_cast<wchar_t>(c) : L'.';
        }
        line[n] = 0;
        out += line;
        out += L"\r\n";
    }
    if (caplen > limit) out += L"… 已截断（原始 " + std::to_wstring(caplen) + L" 字节）";
    return out;
}

std::wstring DetailText(const std::vector<FieldRow>& rows) {
    std::wstring out;
    for (const FieldRow& r : rows) {
        out += std::wstring(static_cast<size_t>(r.depth) * 2, L' ');
        out += r.name;
        if (!r.value.empty()) {
            out += L"  ";
            out += r.value;
        }
        out += L"\r\n";
    }
    return out;
}

}  // namespace pl
