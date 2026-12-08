// IPv6 and 802.1Q parsing.
#include "../src/net/FrameParser.h"
#include "../src/core/Addr.h"

#include <cstdio>
#include <vector>

using pl::FrameInfo;
using pl::IpAddr;
using pl::IpText;
using pl::ParseEthernetFrame;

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

void Append16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(static_cast<uint8_t>(x >> 8));
    v.push_back(static_cast<uint8_t>(x & 0xFF));
}

std::vector<uint8_t> VlanFrame(uint16_t vlanId) {
    std::vector<uint8_t> f = {0x58, 0x02, 0x05, 0xC6, 0x3B, 0x5C, 0x5C, 0xC0, 0xB8, 0xE6, 0x35, 0x7B};
    Append16(f, 0x8100);
    Append16(f, static_cast<uint16_t>(vlanId & 0x0FFF));
    Append16(f, 0x0800);
    f.insert(f.end(), {0x45, 0x00, 0x00, 0x3C, 0x00, 0x01, 0x00, 0x00, 0x40, 0x06, 0x00, 0x00,
                       0xC0, 0xA8, 0x01, 0x05, 0x5D, 0xB8, 0xD8, 0x22});
    Append16(f, 0xC93B);
    Append16(f, 0x01BB);
    f.resize(f.size() + 18, 0);
    return f;
}

std::vector<uint8_t> V6Frame(uint8_t nextHeader, uint16_t sport, uint16_t dport) {
    std::vector<uint8_t> f = {0x58, 0x02, 0x05, 0xC6, 0x3B, 0x5C, 0x5C, 0xC0, 0xB8, 0xE6, 0x35, 0x7B};
    Append16(f, 0x86DD);
    f.push_back(0x60);
    f.push_back(0x00);
    f.push_back(0x00);
    f.push_back(0x00);
    Append16(f, 0x0028);
    f.push_back(nextHeader);
    f.push_back(64);
    const uint8_t src[16] = {0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    const uint8_t dst[16] = {0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2};
    f.insert(f.end(), src, src + 16);
    f.insert(f.end(), dst, dst + 16);
    Append16(f, sport);
    Append16(f, dport);
    f.resize(f.size() + 16, 0);
    return f;
}

}  // namespace

int main() {
    const std::vector<uint8_t> vlan = VlanFrame(100);
    const FrameInfo vf = ParseEthernetFrame(vlan.data(), static_cast<uint32_t>(vlan.size()),
                                            static_cast<uint32_t>(vlan.size()), 1);
    Check(vf.valid, "vlan frame valid");
    Check(vf.vlan && vf.vlanId == 100, "vlan id parsed");
    Check(!vf.src.v6 && vf.src.v4() == 0xC0A80105u, "vlan inner ipv4");
    Check(vf.srcPort == 51515 && vf.dstPort == 443, "vlan tcp port");

    const std::vector<uint8_t> v6 = V6Frame(6, 51515, 443);
    const FrameInfo f6 = ParseEthernetFrame(v6.data(), static_cast<uint32_t>(v6.size()),
                                            static_cast<uint32_t>(v6.size()), 2);
    Check(f6.valid, "ipv6 frame valid");
    Check(f6.src.v6 && f6.dst.v6, "ipv6 addresses flagged");
    Check(f6.srcPort == 51515 && f6.dstPort == 443, "ipv6 tcp ports");
    Check(IpText(f6.src) == L"2001:db8::1", "ipv6 text compressed");
    Check(IpText(f6.dst) == L"2001:db8::2", "ipv6 dst text");
    Check(f6.proto == 6, "ipv6 proto tcp");

    const std::vector<uint8_t> dns = V6Frame(17, 5353, 53);
    const FrameInfo fd = ParseEthernetFrame(dns.data(), static_cast<uint32_t>(dns.size()),
                                            static_cast<uint32_t>(dns.size()), 3);
    Check(fd.valid && fd.proto == 17 && fd.dstPort == 53, "ipv6 udp dns");

    // 802.1Q frames still parse when the payload is short.
    const FrameInfo tiny = ParseEthernetFrame(vlan.data(), 18, 18, 4);
    Check(!tiny.valid, "truncated vlan rejected");

    {
        // IPv4/TCP SYN with a known sequence number and flags.
        std::vector<uint8_t> syn(54, 0);
        syn[12] = 0x08;
        syn[13] = 0x00;
        syn[14] = 0x45;
        syn[16] = 0x00;
        syn[17] = 40;
        syn[23] = 6;
        syn[26] = 10;
        syn[30] = 10;
        syn[27] = 0;
        syn[31] = 2;
        syn[34] = 80;
        syn[35] = 12345 >> 8;
        syn[36] = 12345 & 0xFF;
        syn[37] = 0x50;
        syn[38] = 0x11;
        syn[39] = 0x22;
        syn[40] = 0x33;
        syn[41] = 0x44;
        syn[46] = 0x50;
        syn[47] = 0x02;
        const pl::FrameInfo fs = pl::ParseEthernetFrame(syn.data(), 54, 54, 5);
        Check(fs.valid && fs.proto == 6, "syn frame parsed");
        Check(fs.tcpFlags == 0x02, "syn flag captured");
        Check(fs.tcpSeq == 0x11223344u, "tcp seq captured");
    }

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
