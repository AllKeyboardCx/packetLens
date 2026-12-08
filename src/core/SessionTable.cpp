#include "SessionTable.h"

#include <algorithm>

namespace pl {

void SessionTable::reset() {
    std::lock_guard<std::mutex> lock(mu_);
    map_.clear();
    seen_ = 0;
    evicted_ = 0;
}

void SessionTable::add(IpAddr srcIp, uint16_t srcPort, IpAddr dstIp, uint16_t dstPort, uint8_t proto,
                       uint32_t bytes, uint64_t tsMicros, uint32_t pid, const std::wstring& app) {
    Key key{};
    if (srcIp < dstIp || (srcIp == dstIp && srcPort <= dstPort)) {
        key.ipA = srcIp;
        key.portA = srcPort;
        key.ipB = dstIp;
        key.portB = dstPort;
    } else {
        key.ipA = dstIp;
        key.portA = dstPort;
        key.ipB = srcIp;
        key.portB = srcPort;
    }
    key.proto = proto;

    std::lock_guard<std::mutex> lock(mu_);
    auto it = map_.find(key);
    if (it == map_.end()) {
        SessionRow row{};
        row.ipA = key.ipA;
        row.ipB = key.ipB;
        row.portA = key.portA;
        row.portB = key.portB;
        row.proto = proto;
        row.packets = 1;
        row.bytes = bytes;
        row.firstTs = tsMicros;
        row.lastTs = tsMicros;
        row.pid = pid;
        row.app = app;
        map_.emplace(key, row);
        ++seen_;
        if (map_.size() > kMax) pruneLocked();
        return;
    }
    SessionRow& row = it->second;
    ++row.packets;
    row.bytes += bytes;
    row.lastTs = tsMicros;
    if (row.pid == 0 && pid != 0) {
        row.pid = pid;
        row.app = app;
    }
    if (row.firstTs == 0 || tsMicros < row.firstTs) row.firstTs = tsMicros;
}

void SessionTable::pruneLocked() {
    std::vector<SessionRow*> rows;
    rows.reserve(map_.size());
    for (auto& kv : map_) rows.push_back(&kv.second);
    const size_t keep = kMax * 9 / 10;
    std::nth_element(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(keep), rows.end(),
                     [](const SessionRow* a, const SessionRow* b) { return a->bytes > b->bytes; });
    for (size_t i = keep; i < rows.size(); ++i) {
        SessionRow* victim = rows[i];
        for (auto it = map_.begin(); it != map_.end(); ++it) {
            if (&it->second == victim) {
                map_.erase(it);
                ++evicted_;
                break;
            }
        }
    }
}

std::vector<SessionRow> SessionTable::snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<SessionRow> out;
    out.reserve(map_.size());
    for (const auto& kv : map_) out.push_back(kv.second);
    std::sort(out.begin(), out.end(), [](const SessionRow& a, const SessionRow& b) {
        if (a.packets != b.packets) return a.packets > b.packets;
        return a.bytes > b.bytes;
    });
    return out;
}

uint64_t SessionTable::seen() const {
    std::lock_guard<std::mutex> lock(mu_);
    return seen_;
}

uint64_t SessionTable::evicted() const {
    std::lock_guard<std::mutex> lock(mu_);
    return evicted_;
}

}  // namespace pl
