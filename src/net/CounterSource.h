#pragma once
#include <cstdint>
#include <string>

namespace pl {

// Fallback traffic source: per-interface byte counters, no admin rights required.
class CounterSource {
public:
    bool open(uint32_t ifIndex, std::wstring& err);
    bool sample(uint64_t& inOctets, uint64_t& outOctets, std::wstring& err);
    void close() { ifIndex_ = 0; }

private:
    uint32_t ifIndex_ = 0;
};

}  // namespace pl
