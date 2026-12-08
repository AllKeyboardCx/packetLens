#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace pl {

struct PayloadEntry {
    uint64_t seq = 0;
    uint32_t caplen = 0;
    uint32_t origLen = 0;
    std::vector<uint8_t> bytes;
};

// Keeps the raw bytes of recent frames (budget bounded) for the detail pane and
// for exporting the current filter result as pcap.
class PayloadStore {
public:
    static constexpr size_t kMaxEntries = 200000;
    static constexpr size_t kByteBudget = 48u * 1024u * 1024u;

    void put(uint64_t seq, const uint8_t* data, uint32_t caplen, uint32_t origLen);
    bool get(uint64_t seq, PayloadEntry& out) const;
    void clear();
    size_t size() const;
    uint64_t bytesUsed() const;
    uint64_t oldestSeq() const;   // 0 when empty

private:
    mutable std::mutex mu_;
    std::deque<PayloadEntry> entries_;   // ordered by seq, oldest first
    uint64_t totalBytes_ = 0;
};

}  // namespace pl
