#include "FrameParser.h"
#include <cstdio>

namespace pl {

namespace {
inline uint16_t Read16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
inline uint32_t Read32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
}  // namespace

std::string IpToString(uint32_t ip) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
    return std::string(buf);
}

FrameInfo ParseEthernetFrame(const uint8_t* data, uint32_t caplen, uint32_t origLen, uint64_t tsMicros) {
    FrameInfo info;
    info.caplen = caplen;
    info.origLen = origLen;
    info.tsMicros = tsMicros;

    if (!data || caplen < 14) return info;

    uint16_t etherType = Read16(data + 12);
    uint32_t off = 14;

    // 802.1Q / 802.1ad tags (up to three nested tags)
    int tags = 0;
    while ((etherType == 0x8100 || etherType == 0x88A8 || etherType == 0x9100) && tags < 3) {
        if (caplen < off + 4) return info;
        info.vlan = true;
        info.vlanId = static_cast<uint16_t>(Read16(data + off) & 0x0FFF);
        etherType = Read16(data + off + 2);
        off += 4;
        ++tags;
    }

    if (etherType == 0x0800) {
        if (caplen < off + 20) return info;
        const uint8_t versionIhl = data[off];
        if ((versionIhl >> 4) != 4) return info;
        const uint32_t ihl = (versionIhl & 0x0F) * 4u;
        if (ihl < 20u || caplen < off + ihl) return info;

        const uint32_t totalLen = Read16(data + off + 2);
        if (totalLen < ihl) return info;

        // Fragmented IPv4 is skipped (no reassembly in this build).
        const uint16_t fragField = Read16(data + off + 6);
        if ((fragField & 0x3FFF) != 0) return info;

        info.proto = data[off + 9];
        info.src = IpAddr::V4(Read32(data + off + 12));
        info.dst = IpAddr::V4(Read32(data + off + 16));

        if (info.proto == 6 || info.proto == 17) {
            const uint32_t l4 = off + ihl;
            if (caplen >= l4 + 4) {
                info.srcPort = Read16(data + l4);
                info.dstPort = Read16(data + l4 + 2);
            }
            if (info.proto == 6 && caplen >= l4 + 20) {
                info.tcpSeq = Read32(data + l4 + 4);
                info.tcpFlags = data[l4 + 13];
            }
        }
        info.valid = true;
        return info;
    }

    if (etherType == 0x86DD) {
        if (caplen < off + 40) return info;
        if ((data[off] >> 4) != 6) return info;
        uint8_t next = data[off + 6];
        // Skip the common extension headers so transport ports stay correct.
        uint32_t l4 = off + 40;
        int guard = 0;
        while ((next == 0 || next == 43 || next == 60) && guard < 4) {
            if (caplen < l4 + 8) return info;
            const uint8_t lengthUnits = data[l4 + 1];
            next = data[l4];
            l4 += (static_cast<uint32_t>(lengthUnits) + 1u) * 8u;
            ++guard;
        }
        info.proto = next;
        info.src = IpAddr::V6(data + off + 8);
        info.dst = IpAddr::V6(data + off + 24);
        if ((next == 6 || next == 17) && caplen >= l4 + 4) {
            info.srcPort = Read16(data + l4);
            info.dstPort = Read16(data + l4 + 2);
        }
        if (next == 6 && caplen >= l4 + 20) {
            info.tcpSeq = Read32(data + l4 + 4);
            info.tcpFlags = data[l4 + 13];
        }
        info.valid = true;
        return info;
    }

    return info;
}

}  // namespace pl
