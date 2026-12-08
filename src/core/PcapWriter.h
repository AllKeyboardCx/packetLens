#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace pl {

// Minimal classic-pcap writer (linktype 1, Ethernet).
class PcapWriter {
public:
    ~PcapWriter();
    bool open(const std::wstring& path, std::wstring& err);
    bool write(uint64_t tsMicros, const uint8_t* data, uint32_t caplen, uint32_t origLen,
               std::wstring& err);
    bool close();
    bool isOpen() const { return f_ != nullptr; }

private:
    FILE* f_ = nullptr;
    uint64_t frames_ = 0;
};

}  // namespace pl
