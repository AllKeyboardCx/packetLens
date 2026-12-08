#include "FrameStore.h"

namespace pl {

FrameStore::FrameStore() { ring_.resize(kCapacity); }

uint64_t FrameStore::push(const StoredFrame& frame) {
    std::lock_guard<std::mutex> lock(mu_);
    const uint64_t seq = total_ + 1;
    ring_[head_] = frame;
    ring_[head_].seq = seq;
    head_ = (head_ + 1) % kCapacity;
    if (count_ < kCapacity) ++count_;
    ++total_;
    return seq;
}

void FrameStore::copyAll(std::vector<StoredFrame>& out) const {
    std::lock_guard<std::mutex> lock(mu_);
    out.clear();
    out.reserve(count_);
    const size_t start = count_ == kCapacity ? head_ : 0;
    for (size_t i = 0; i < count_; ++i) {
        out.push_back(ring_[(start + i) % kCapacity]);
    }
}

size_t FrameStore::size() const {
    std::lock_guard<std::mutex> lock(mu_);
    return count_;
}

uint64_t FrameStore::totalSeen() const {
    std::lock_guard<std::mutex> lock(mu_);
    return total_;
}

void FrameStore::clear() {
    std::lock_guard<std::mutex> lock(mu_);
    head_ = 0;
    count_ = 0;
    total_ = 0;
}

}  // namespace pl
