#pragma once
#include <string>
#include <vector>
#include "Addr.h"
#include "FrameStore.h"

namespace pl {

// Small in-process filter language for stored frames.
//   tcp / udp / icmp / other          protocol
//   port 443 / sport 53 / dport 53    port (either side / source / destination)
//   host 1.2.3.4 / src .. / dst ..    address
//   up / down / dir=up                direction
//   len>1000 len>=64 len<100 len=60   frame length
//   tcp or udp                        alternatives; whitespace means AND
class FrameFilter {
public:
    bool parse(const std::wstring& text, std::wstring& error);
    bool match(const StoredFrame& frame) const;
    bool empty() const { return alternatives_.empty(); }

private:
    enum class Kind { Proto, Other, Port, SPort, DPort, Host, Src, Dst, Dir, Len, Ip6, Vlan };
    enum class Cmp { Eq, Gt, Ge, Lt, Le };

    struct Term {
        Kind kind = Kind::Proto;
        Cmp cmp = Cmp::Eq;
        uint32_t value = 0;
        IpAddr addr;   // Host/Src/Dst
    };

    std::vector<std::vector<Term>> alternatives_;
};

// Shared helper: "1.2.3.4" -> host-order value.
bool ParseIpv4(const std::wstring& text, uint32_t& hostOrder);

// Accepts IPv4 and IPv6 literals.
bool ParseIpLiteral(const std::wstring& text, IpAddr& out);

}  // namespace pl
