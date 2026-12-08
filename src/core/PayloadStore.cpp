#include "PayloadStore.h"

#include <algorithm>

namespace pl {

void PayloadStore::put(uint64_t seq, const uint8_t* data, uint32_t caplen, uint32_t origLen) {
    if (!data || caplen == 0) return;
    std::lock_guard<std::mutex> lock(mu_);
    PayloadEntry e;
    e.seq = seq;
    e.caplen = caplen;
    e.origLen = origLen;
    e.bytes.assign(data, data + caplen);
    totalBytes_ += caplen;
    entries_.push_back(std::move(e));
    while (entries_.size() > kMaxEntries || totalBytes_ > kByteBudget) {
        totalBytes_ -= entries_.front().caplen;
        entries_.pop_front();
    }
}

bool PayloadStore::get(uint64_t seq, PayloadEntry& out) const {
    std::lock_guard<std::mutex> lock(mu_);
    const auto it = std::lower_bound(entries_.begin(), entries_.end(), seq,
                                     [](const PayloadEntry& e, uint64_t v) { return e.seq < v; });
    if (it == entries_.end() || it->seq != seq) return false;
    out = *it;
    return true;
}

void PayloadStore::clear() {
    std::lock_guard<std::mutex> lock(mu_);
    entries_.clear();
    totalBytes_ = 0;
}

size_t PayloadStore::size() const {
    std::lock_guard<std::mutex> lock(mu_);
    return entries_.size();
}

uint64_t PayloadStore::bytesUsed() const {
    std::lock_guard<std::mutex> lock(mu_);
    return totalBytes_;
}

uint64_t PayloadStore::oldestSeq() const {
    std::lock_guard<std::mutex> lock(mu_);
    return entries_.empty() ? 0 : entries_.front().seq;
}

}  // namespace pl
