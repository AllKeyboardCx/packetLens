#include "FilterExpr.h"

#include "Addr.h"

namespace pl::fx {
namespace {

std::wstring Port(uint16_t port) { return std::to_wstring(port); }

}  // namespace

std::wstring HostExpr(const IpAddr& ip) { return L"host " + IpText(ip); }

// Whitespace is AND in the filter grammar ("and" is not a keyword), so terms are
// simply separated by spaces.
std::wstring SessionExpr(const SessionRow& r) {
    return HostExpr(r.ipA) + L" port " + Port(r.portA) + L" or " + HostExpr(r.ipB) + L" port " + Port(r.portB);
}

std::wstring FrameExpr(const IpAddr& src, uint16_t sport, const IpAddr& dst, uint16_t dport) {
    return HostExpr(src) + L" port " + Port(sport) + L" " + HostExpr(dst) + L" port " + Port(dport);
}

std::wstring FieldFilter(const std::wstring& name, const std::wstring& value, uint8_t proto) {
    if (name == L"源地址") return L"src " + value;
    if (name == L"目的地址") return L"dst " + value;
    if (name == L"源端口") return L"sport " + value;
    if (name == L"目的端口") return L"dport " + value;
    if (name == L"协议") {
        if (value == L"6") return L"tcp";
        if (value == L"17") return L"udp";
        if (value == L"1") return L"icmp";
        return std::wstring();
    }
    if (name == L"TCP" && proto == 6) return L"tcp";
    if (name == L"UDP" && proto == 17) return L"udp";
    return std::wstring();
}

std::wstring BpfHost(const IpAddr& ip) { return (ip.v6 ? L"ip6 host " : L"host ") + IpText(ip); }

std::wstring SessionBpf(const SessionRow& r) {
    return L"(" + BpfHost(r.ipA) + L" and port " + Port(r.portA) + L") or (" + BpfHost(r.ipB) + L" and port " +
           Port(r.portB) + L")";
}

std::wstring FrameBpf(const IpAddr& src, uint16_t sport, const IpAddr& dst, uint16_t dport) {
    return L"(" + BpfHost(src) + L" and port " + Port(sport) + L") and (" + BpfHost(dst) + L" and port " +
           Port(dport) + L")";
}

}  // namespace pl::fx
