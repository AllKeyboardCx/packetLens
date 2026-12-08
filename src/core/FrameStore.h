#pragma once
#include <cstdint>

#include "Addr.h"
#include <mutex>
#include <vector>

namespace pl {

// One captured frame, compact enough to keep a few hundred thousand in memory.
struct StoredFrame {
    uint64_t tsMicros = 0;   // pcap timestamp
    IpAddr src;              // IPv4 or IPv6
    IpAddr dst;
    bool vlan = false;
    uint16_t vlanId = 0;
    uint16_t srcPort = 0;
    uint16_t dstPort = 0;
    uint8_t proto = 0;       // 6 TCP, 17 UDP, other values kept as-is
    uint8_t outbound = 0;    // 1 up, 0 down
    uint8_t tcpFlags = 0;    // TCP flags (0 for non-TCP)
    uint32_t tcpSeq = 0;     // TCP sequence number (0 for non-TCP)
    uint32_t len = 0;        // original frame length
    uint32_t pid = 0;        // owning process (0 = unknown / offline file)
    uint64_t seq = 0;        // monotonic id, used to look up raw bytes
};

// Bounded ring buffer: the newest kCapacity frames survive.
class FrameStore {
public:
    static constexpr size_t kCapacity = 200000;

    FrameStore();

    uint64_t push(const StoredFrame& frame);          // capture thread, returns seq
    void copyAll(std::vector<StoredFrame>& out) const;  // oldest -> newest
    size_t size() const;
    uint64_t totalSeen() const;
    void clear();

private:
    mutable std::mutex mu_;
    std::vector<StoredFrame> ring_;
    size_t head_ = 0;    // index of the oldest entry once full
    size_t count_ = 0;
    uint64_t total_ = 0;
};

}  // namespace pl
