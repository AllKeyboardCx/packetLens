#pragma once
#include <cstdint>
#include <string>
#include "../core/Addr.h"

namespace pl {

struct FrameInfo {
    uint64_t tsMicros = 0;
    uint32_t caplen = 0;
    uint32_t origLen = 0;
    bool valid = false;      // ethernet + (ipv4 or ipv6) parsed successfully
    bool vlan = false;
    uint16_t vlanId = 0;
    uint8_t proto = 0;       // 6 TCP, 17 UDP, other
    IpAddr src;
    IpAddr dst;
    uint16_t srcPort = 0;
    uint16_t dstPort = 0;
    uint8_t tcpFlags = 0;    // TCP flag byte (SYN/ACK/...), 0 for non-TCP
    uint32_t tcpSeq = 0;     // TCP sequence number, 0 for non-TCP
};

std::string IpToString(uint32_t hostOrderIp);

// data/caplen come from the capture. Never reads past caplen.
FrameInfo ParseEthernetFrame(const uint8_t* data, uint32_t caplen, uint32_t origLen, uint64_t tsMicros);

}  // namespace pl
