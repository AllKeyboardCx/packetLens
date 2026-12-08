#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace pl {

struct FrameRow {
    std::wstring time;
    bool outbound = false;
    std::string src;
    std::string dst;
    uint16_t sport = 0;
    uint16_t dport = 0;
    uint8_t proto = 0;
    uint32_t len = 0;
};

struct Snapshot {
    double upRate = 0.0;
    double downRate = 0.0;
    uint64_t upBytes = 0;
    uint64_t downBytes = 0;
    uint64_t frames = 0;
    uint64_t otherFrames = 0;
    uint64_t dropped = 0;
    std::vector<float> upHistory;
    std::vector<float> downHistory;
    std::vector<FrameRow> frames0;
    uint64_t protoBytes[3] = {0, 0, 0};    // TCP, UDP, other
    uint64_t protoFrames[3] = {0, 0, 0};
};

class TrafficModel {
public:
    void reset();

    // Producer side (capture thread)
    void addOutbound(uint32_t bytes);
    void addInbound(uint32_t bytes);
    void addProtocol(uint8_t proto, uint32_t bytes);
    void addOtherFrame();
    void addDropped(uint64_t n);
    void pushFrame(const FrameRow& row);

    // Consumer side (UI thread), called every ~100ms
    void tick(double dtSeconds);
    Snapshot snapshot() const;

    static constexpr size_t kHistorySamples = 120;  // 0.5 s per sample => 60 s

private:
    mutable std::mutex mu_;
    uint64_t pendingUp_ = 0;
    uint64_t pendingDown_ = 0;
    uint64_t upBytes_ = 0;
    uint64_t downBytes_ = 0;
    uint64_t frames_ = 0;
    uint64_t otherFrames_ = 0;
    uint64_t dropped_ = 0;
    uint64_t protoBytes_[3] = {0, 0, 0};
    uint64_t protoFrames_[3] = {0, 0, 0};
    std::deque<float> upHist_;
    std::deque<float> downHist_;
    std::deque<FrameRow> rows_;
    double sampleAcc_ = 0.0;
    double upRate_ = 0.0;
    double downRate_ = 0.0;
};

}  // namespace pl
