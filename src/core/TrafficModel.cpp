#include "TrafficModel.h"
#include <algorithm>

namespace pl {

void TrafficModel::reset() {
    std::lock_guard<std::mutex> lock(mu_);
    pendingUp_ = pendingDown_ = 0;
    upBytes_ = downBytes_ = 0;
    frames_ = otherFrames_ = dropped_ = 0;
    for (int i = 0; i < 3; ++i) {
        protoBytes_[i] = 0;
        protoFrames_[i] = 0;
    }
    upHist_.clear();
    downHist_.clear();
    rows_.clear();
    sampleAcc_ = 0.0;
    upRate_ = downRate_ = 0.0;
}

void TrafficModel::addOutbound(uint32_t bytes) {
    std::lock_guard<std::mutex> lock(mu_);
    pendingUp_ += bytes;
    upBytes_ += bytes;
}

void TrafficModel::addInbound(uint32_t bytes) {
    std::lock_guard<std::mutex> lock(mu_);
    pendingDown_ += bytes;
    downBytes_ += bytes;
}

void TrafficModel::addProtocol(uint8_t proto, uint32_t bytes) {
    std::lock_guard<std::mutex> lock(mu_);
    const int idx = proto == 6 ? 0 : (proto == 17 ? 1 : 2);
    protoFrames_[idx] += 1;
    protoBytes_[idx] += bytes;
    frames_ += 1;
}

void TrafficModel::addOtherFrame() {
    std::lock_guard<std::mutex> lock(mu_);
    otherFrames_ += 1;
    frames_ += 1;
}

void TrafficModel::addDropped(uint64_t n) {
    std::lock_guard<std::mutex> lock(mu_);
    dropped_ += n;
}

void TrafficModel::pushFrame(const FrameRow& row) {
    std::lock_guard<std::mutex> lock(mu_);
    rows_.push_front(row);
    if (rows_.size() > 200) rows_.pop_back();
}

void TrafficModel::tick(double dtSeconds) {
    if (dtSeconds <= 0.0) return;
    std::lock_guard<std::mutex> lock(mu_);

    const double upInst = static_cast<double>(pendingUp_) / dtSeconds;
    const double downInst = static_cast<double>(pendingDown_) / dtSeconds;
    pendingUp_ = 0;
    pendingDown_ = 0;

    const double k = std::min(1.0, dtSeconds / 0.45);
    upRate_ += (upInst - upRate_) * k;
    downRate_ += (downInst - downRate_) * k;

    sampleAcc_ += dtSeconds;
    while (sampleAcc_ >= 0.5) {
        sampleAcc_ -= 0.5;
        upHist_.push_back(static_cast<float>(upRate_));
        downHist_.push_back(static_cast<float>(downRate_));
        while (upHist_.size() > kHistorySamples) upHist_.pop_front();
        while (downHist_.size() > kHistorySamples) downHist_.pop_front();
    }
}

Snapshot TrafficModel::snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    Snapshot s;
    s.upRate = upRate_;
    s.downRate = downRate_;
    s.upBytes = upBytes_;
    s.downBytes = downBytes_;
    s.frames = frames_;
    s.otherFrames = otherFrames_;
    s.dropped = dropped_;
    s.upHistory.assign(upHist_.begin(), upHist_.end());
    s.downHistory.assign(downHist_.begin(), downHist_.end());
    const size_t n = std::min<size_t>(rows_.size(), 64);
    s.frames0.reserve(n);
    for (size_t i = 0; i < n; ++i) s.frames0.push_back(rows_[i]);
    for (int i = 0; i < 3; ++i) {
        s.protoBytes[i] = protoBytes_[i];
        s.protoFrames[i] = protoFrames_[i];
    }
    return s;
}

}  // namespace pl
