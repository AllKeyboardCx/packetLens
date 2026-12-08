#include "Filter.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cwchar>
#include <sstream>

namespace pl {

namespace {

std::wstring Lower(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

bool ParseNumber(const std::wstring& text, unsigned long maxValue, uint32_t& out) {
    if (text.empty()) return false;
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(text.c_str(), &end, 10);
    if (!end || *end != L'\0') return false;
    if (v > maxValue) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

}  // namespace

bool ParseIpv4(const std::wstring& text, uint32_t& hostOrder) {
    IN_ADDR addr{};
    if (::InetPtonW(AF_INET, text.c_str(), &addr) != 1) return false;
    hostOrder = ntohl(addr.S_un.S_addr);
    return true;
}

bool ParseIpLiteral(const std::wstring& text, IpAddr& out) {
    if (text.find(L':') == std::wstring::npos) {
        uint32_t v4 = 0;
        if (!ParseIpv4(text, v4)) return false;
        out = IpAddr::V4(v4);
        return true;
    }
    // IPv6: 8 groups of hex, "::" once, optional IPv4 tail is not supported.
    uint16_t groups[8] = {};
    int count = 0;
    int gap = -1;
    size_t i = 0;
    const size_t n = text.size();
    if (n < 2) return false;
    while (i < n) {
        if (text[i] == L':') {
            if (i + 1 < n && text[i + 1] == L':') {
                if (gap >= 0) return false;
                gap = count;
                i += 2;
                if (i == n) break;
                continue;
            }
            ++i;
            continue;
        }
        size_t j = i;
        while (j < n && text[j] != L':') ++j;
        if (j - i > 4 || count >= 8) return false;
        uint32_t v = 0;
        for (size_t k = i; k < j; ++k) {
            const wchar_t c = text[k];
            uint32_t digit = 0;
            if (c >= L'0' && c <= L'9') digit = static_cast<uint32_t>(c - L'0');
            else if (c >= L'a' && c <= L'f') digit = static_cast<uint32_t>(c - L'a') + 10;
            else return false;
            v = (v << 4) | digit;
        }
        groups[count++] = static_cast<uint16_t>(v);
        i = j;
    }
    if (gap >= 0) {
        const int tail = count - gap;
        if (count >= 8) return false;
        for (int k = 0; k < tail; ++k) groups[7 - k] = groups[count - 1 - k];
        for (int k = gap; k < 8 - tail; ++k) groups[k] = 0;
        count = 8;
    }
    if (count != 8) return false;
    uint8_t bytes[16];
    for (int k = 0; k < 8; ++k) {
        bytes[k * 2] = static_cast<uint8_t>(groups[k] >> 8);
        bytes[k * 2 + 1] = static_cast<uint8_t>(groups[k] & 0xFF);
    }
    out = IpAddr::V6(bytes);
    return true;
}

bool FrameFilter::parse(const std::wstring& text, std::wstring& error) {
    alternatives_.clear();
    error.clear();

    // "||" is the same as "or"
    std::wstring normalized;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'|' && i + 1 < text.size() && text[i + 1] == L'|') {
            normalized += L" or ";
            ++i;
        } else {
            normalized += text[i];
        }
    }

    std::wistringstream stream(normalized);
    std::vector<std::wstring> tokens;
    std::wstring token;
    while (stream >> token) tokens.push_back(Lower(token));
    if (tokens.empty()) return true;  // empty filter matches everything

    if (tokens.size() > 16) {
        error = L"过滤条件太多（最多 16 个词）";
        return false;
    }

    std::vector<Term> current;
    for (size_t i = 0; i < tokens.size(); ++i) {
        const std::wstring& tok = tokens[i];

        if (tok == L"or") {
            if (current.empty()) {
                error = L"or 前面缺少条件";
                return false;
            }
            alternatives_.push_back(current);
            current.clear();
            continue;
        }

        auto takeNext = [&](std::wstring& out) {
            if (i + 1 >= tokens.size()) return false;
            out = tokens[++i];
            return true;
        };

        Term term;
        if (tok == L"tcp") {
            term.kind = Kind::Proto;
            term.value = 6;
        } else if (tok == L"udp") {
            term.kind = Kind::Proto;
            term.value = 17;
        } else if (tok == L"icmp") {
            term.kind = Kind::Proto;
            term.value = 1;
        } else if (tok == L"other") {
            term.kind = Kind::Other;
        } else if (tok == L"ip6" || tok == L"ipv6") {
            term.kind = Kind::Ip6;
        } else if (tok == L"vlan") {
            term.kind = Kind::Vlan;
            term.value = 0;
            std::wstring arg;
            if (i + 1 < tokens.size()) {
                uint32_t vid = 0;
                if (ParseNumber(tokens[i + 1], 4094, vid)) {
                    term.value = vid;
                    ++i;
                }
            }
        } else if (tok == L"ip" || tok == L"all") {
            continue;
        } else if (tok == L"up") {
            term.kind = Kind::Dir;
            term.value = 1;
        } else if (tok == L"down") {
            term.kind = Kind::Dir;
            term.value = 0;
        } else if (tok.rfind(L"dir=", 0) == 0) {
            const std::wstring v = tok.substr(4);
            if (v != L"up" && v != L"down") {
                error = L"dir 只能是 up 或 down";
                return false;
            }
            term.kind = Kind::Dir;
            term.value = v == L"up" ? 1 : 0;
        } else if (tok == L"port" || tok == L"sport" || tok == L"dport") {
            std::wstring arg;
            if (!takeNext(arg)) {
                error = tok + L" 后面需要端口号";
                return false;
            }
            uint32_t value = 0;
            if (!ParseNumber(arg, 65535, value)) {
                error = L"端口号无效：" + arg;
                return false;
            }
            term.kind = tok == L"port" ? Kind::Port : (tok == L"sport" ? Kind::SPort : Kind::DPort);
            term.value = value;
        } else if (tok == L"host" || tok == L"src" || tok == L"dst") {
            std::wstring arg;
            if (!takeNext(arg)) {
                error = tok + L" 后面需要 IPv4 地址";
                return false;
            }
            IpAddr ip;
            if (!ParseIpLiteral(arg, ip)) {
                error = L"无效的 IP 地址：" + arg;
                return false;
            }
            term.kind = tok == L"host" ? Kind::Host : (tok == L"src" ? Kind::Src : Kind::Dst);
            term.addr = ip;
        } else if (tok.rfind(L"len", 0) == 0) {
            std::wstring rest = tok.substr(3);
            Cmp cmp = Cmp::Eq;
            if (rest.rfind(L">=", 0) == 0) {
                cmp = Cmp::Ge;
                rest = rest.substr(2);
            } else if (rest.rfind(L"<=", 0) == 0) {
                cmp = Cmp::Le;
                rest = rest.substr(2);
            } else if (rest.rfind(L">", 0) == 0) {
                cmp = Cmp::Gt;
                rest = rest.substr(1);
            } else if (rest.rfind(L"<", 0) == 0) {
                cmp = Cmp::Lt;
                rest = rest.substr(1);
            } else if (rest.rfind(L"=", 0) == 0) {
                cmp = Cmp::Eq;
                rest = rest.substr(1);
            } else {
                error = L"len 需要比较式，例如 len>1000";
                return false;
            }
            uint32_t value = 0;
            if (!ParseNumber(rest, 65535, value)) {
                error = L"长度值无效：" + rest;
                return false;
            }
            term.kind = Kind::Len;
            term.cmp = cmp;
            term.value = value;
        } else {
            error = L"无法识别的词：" + tok;
            return false;
        }
        current.push_back(term);
    }

    if (current.empty()) {
        error = L"or 后面缺少条件";
        return false;
    }
    alternatives_.push_back(current);
    if (alternatives_.size() > 8) {
        error = L"过滤分组太多（最多 8 组）";
        alternatives_.clear();
        return false;
    }
    return true;
}

bool FrameFilter::match(const StoredFrame& frame) const {
    if (alternatives_.empty()) return true;

    for (const auto& group : alternatives_) {
        bool matchedAll = true;
        for (const Term& term : group) {
            bool ok = false;
            switch (term.kind) {
                case Kind::Proto: ok = frame.proto == term.value; break;
                case Kind::Other:
                    ok = frame.proto != 6 && frame.proto != 17 && frame.proto != 1 && frame.proto != 58;
                    break;
                case Kind::Port: ok = frame.srcPort == term.value || frame.dstPort == term.value; break;
                case Kind::SPort: ok = frame.srcPort == term.value; break;
                case Kind::DPort: ok = frame.dstPort == term.value; break;
                case Kind::Host: ok = frame.src == term.addr || frame.dst == term.addr; break;
                case Kind::Src: ok = frame.src == term.addr; break;
                case Kind::Dst: ok = frame.dst == term.addr; break;
                case Kind::Ip6: ok = frame.src.v6; break;
                case Kind::Vlan: ok = frame.vlan && (term.value == 0 || frame.vlanId == term.value); break;
                case Kind::Dir: ok = (frame.outbound != 0) == (term.value == 1); break;
                case Kind::Len:
                    switch (term.cmp) {
                        case Cmp::Eq: ok = frame.len == term.value; break;
                        case Cmp::Gt: ok = frame.len > term.value; break;
                        case Cmp::Ge: ok = frame.len >= term.value; break;
                        case Cmp::Lt: ok = frame.len < term.value; break;
                        case Cmp::Le: ok = frame.len <= term.value; break;
                    }
                    break;
            }
            if (!ok) {
                matchedAll = false;
                break;
            }
        }
        if (matchedAll) return true;
    }
    return false;
}

}  // namespace pl
