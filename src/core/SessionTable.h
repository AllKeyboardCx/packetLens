#pragma once
#include <cstdint>

#include "Addr.h"
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace pl {

struct SessionRow {
    IpAddr ipA;   // lower (ip, port) endpoint
    IpAddr ipB;
    uint16_t portA = 0;
    uint16_t portB = 0;
    uint8_t proto = 0;
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t firstTs = 0;
    uint64_t lastTs = 0;
    uint32_t pid = 0;
    std::wstring app;   // process name, empty when unknown
};

// Groups frames into bidirectional flows by normalized 5-tuple.
class SessionTable {
public:
    static constexpr size_t kMax = 50000;

    void reset();
    void add(IpAddr srcIp, uint16_t srcPort, IpAddr dstIp, uint16_t dstPort, uint8_t proto,
             uint32_t bytes, uint64_t tsMicros, uint32_t pid = 0, const std::wstring& app = std::wstring());
    std::vector<SessionRow> snapshot() const;  // sorted by packets desc
    uint64_t seen() const;
    uint64_t evicted() const;

private:
    struct Key {
        IpAddr ipA;
        IpAddr ipB;
        uint16_t portA;
        uint16_t portB;
        uint8_t proto;
        bool operator<(const Key& o) const {
            if (proto != o.proto) return proto < o.proto;
            if (ipA != o.ipA) return ipA < o.ipA;
            if (ipB != o.ipB) return ipB < o.ipB;
            if (portA != o.portA) return portA < o.portA;
            return portB < o.portB;
        }
    };

    void pruneLocked();

    mutable std::mutex mu_;
    std::map<Key, SessionRow> map_;
    uint64_t seen_ = 0;
    uint64_t evicted_ = 0;
};

}  // namespace pl
