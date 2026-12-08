// Filter expressions built from sessions / frames must parse and match as intended.
#include "../src/core/FilterExpr.h"

#include <cstdio>
#include <string>

#include "../src/core/Addr.h"
#include "../src/core/Filter.h"

namespace {

int gChecks = 0;
int gFail = 0;

void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

pl::StoredFrame Frame(const wchar_t* src, uint16_t sport, const wchar_t* dst, uint16_t dport, uint8_t proto) {
    pl::StoredFrame f;
    pl::ParseIpLiteral(src, f.src);
    pl::ParseIpLiteral(dst, f.dst);
    f.srcPort = sport;
    f.dstPort = dport;
    f.proto = proto;
    f.len = 60;
    return f;
}

bool Matches(const std::wstring& expr, const pl::StoredFrame& f, bool* parsed = nullptr) {
    pl::FrameFilter filter;
    std::wstring err;
    const bool ok = filter.parse(expr, err);
    if (parsed) *parsed = ok;
    if (!ok) {
        std::printf("parse error for [%ls]: %ls\n", expr.c_str(), err.c_str());
        return false;
    }
    return filter.match(f);
}

}  // namespace

int main() {
    pl::SessionRow s;
    pl::ParseIpLiteral(L"192.168.1.10", s.ipA);
    s.portA = 51000;
    pl::ParseIpLiteral(L"93.184.216.34", s.ipB);
    s.portB = 443;
    s.proto = 6;
    s.packets = 10;
    s.bytes = 1000;

    const std::wstring expr = pl::fx::SessionExpr(s);
    Check(!expr.empty(), "session expr not empty");
    Check(expr.find(L"192.168.1.10") != std::wstring::npos, "session expr has endpoint A");
    Check(expr.find(L"93.184.216.34") != std::wstring::npos, "session expr has endpoint B");
    Check(expr.find(L'[') == std::wstring::npos, "session expr has no brackets");
    Check(expr.find(L" or ") != std::wstring::npos, "session expr joins with or");

    bool parsed = false;
    Matches(expr, Frame(L"192.168.1.10", 51000, L"93.184.216.34", 443, 6), &parsed);
    Check(parsed, "session expr parses");
    Check(Matches(expr, Frame(L"192.168.1.10", 51000, L"93.184.216.34", 443, 6)), "matches outbound frame");
    Check(Matches(expr, Frame(L"93.184.216.34", 443, L"192.168.1.10", 51000, 6)), "matches reverse frame");
    // The expression is the union of both endpoints, so A:51000 talking elsewhere still matches;
    // unrelated endpoints must not.
    Check(!Matches(expr, Frame(L"192.168.1.10", 1234, L"93.184.216.34", 80, 6)), "ignores other ports");
    Check(Matches(expr, Frame(L"192.168.1.10", 51000, L"8.8.8.8", 53, 6)), "matches endpoint A alone");
    Check(!Matches(expr, Frame(L"10.0.0.1", 51000, L"93.184.216.34", 80, 6)), "ignores other hosts and ports");

    Check(Matches(pl::fx::HostExpr(s.ipB), Frame(L"93.184.216.34", 1, L"10.0.0.1", 2, 6)), "host expr matches as source");
    Check(Matches(pl::fx::HostExpr(s.ipB), Frame(L"10.0.0.1", 2, L"93.184.216.34", 1, 6)), "host expr matches as destination");
    Check(!Matches(pl::fx::HostExpr(s.ipA), Frame(L"93.184.216.34", 1, L"10.0.0.1", 2, 6)), "host expr rejects others");

    const std::wstring frameExpr = pl::fx::FrameExpr(s.ipA, s.portA, s.ipB, s.portB);
    Check(Matches(frameExpr, Frame(L"192.168.1.10", 51000, L"93.184.216.34", 443, 6)), "frame expr matches exact frame");
    Check(!Matches(frameExpr, Frame(L"192.168.1.10", 1234, L"93.184.216.34", 443, 6)), "frame expr rejects other source port");

    // IPv6 endpoints use the compressed literal without brackets.
    pl::SessionRow s6;
    pl::ParseIpLiteral(L"2001:db8::1", s6.ipA);
    s6.portA = 1234;
    pl::ParseIpLiteral(L"2001:db8::2", s6.ipB);
    s6.portB = 80;
    s6.proto = 17;
    const std::wstring expr6 = pl::fx::SessionExpr(s6);
    Check(expr6.find(L'[') == std::wstring::npos, "ipv6 expr has no brackets");
    Check(Matches(expr6, Frame(L"2001:db8::1", 1234, L"2001:db8::2", 80, 17)), "ipv6 expr matches frame");
    Check(Matches(expr6, Frame(L"2001:db8::1", 1234, L"2001:db8::3", 80, 17)), "ipv6 expr matches endpoint A alone");
    Check(!Matches(expr6, Frame(L"2001:db8::9", 1234, L"2001:db8::8", 80, 17)), "ipv6 expr rejects unrelated hosts");

    const std::wstring bpf = pl::fx::SessionBpf(s);
    Check(bpf.find(L"(host 192.168.1.10 and port 51000)") != std::wstring::npos, "bpf has first endpoint group");
    Check(bpf.find(L"(host 93.184.216.34 and port 443)") != std::wstring::npos, "bpf has second endpoint group");
    const std::wstring bpf6 = pl::fx::SessionBpf(s6);
    Check(bpf6.find(L"ip6 host 2001:db8::1") != std::wstring::npos, "bpf adds ip6 qualifier");
    const std::wstring fbpf = pl::fx::FrameBpf(s.ipA, s.portA, s.ipB, s.portB);
    Check(fbpf.find(L"port 443") != std::wstring::npos && fbpf.find(L"and") != std::wstring::npos, "frame bpf mentions both ports");

    // Detail-field mapping used by the clickable field pane.
    Check(pl::fx::FieldFilter(L"源地址", L"10.0.0.1", 6) == L"src 10.0.0.1", "field src address");
    Check(pl::fx::FieldFilter(L"目的地址", L"2001:db8::2", 6) == L"dst 2001:db8::2", "field dst ipv6");
    Check(pl::fx::FieldFilter(L"源端口", L"51000", 6) == L"sport 51000", "field sport");
    Check(pl::fx::FieldFilter(L"目的端口", L"443", 6) == L"dport 443", "field dport");
    Check(pl::fx::FieldFilter(L"协议", L"6", 6) == L"tcp", "proto 6 -> tcp");
    Check(pl::fx::FieldFilter(L"协议", L"17", 17) == L"udp", "proto 17 -> udp");
    Check(pl::fx::FieldFilter(L"协议", L"1", 1) == L"icmp", "proto 1 -> icmp");
    Check(pl::fx::FieldFilter(L"协议", L"47", 47).empty(), "unknown proto not filterable");
    Check(pl::fx::FieldFilter(L"TCP", L"", 6) == L"tcp", "tcp section row");
    Check(pl::fx::FieldFilter(L"UDP", L"", 6).empty(), "udp row on tcp frame ignored");
    Check(pl::fx::FieldFilter(L"TTL", L"64", 6).empty(), "ttl not filterable");
    Check(Matches(pl::fx::FieldFilter(L"目的端口", L"443", 6), Frame(L"1.2.3.4", 5000, L"5.6.7.8", 443, 6)),
          "field filter applies");

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
