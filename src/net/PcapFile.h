#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace pl {

struct PcapFileInfo {
    bool ng = false;          // pcapng
    bool swapped = false;     // file byte order differs from host
    uint32_t linkType = 0;
    uint32_t snaplen = 0;
    unsigned tsPow = 6;       // timestamp ticks are 10^-tsPow seconds
};

// Sequential reader for classic pcap and the pcapng subset (SHB / IDB / EPB).
class PcapFileReader {
public:
    ~PcapFileReader();
    bool open(const std::wstring& path, PcapFileInfo& info, std::wstring& err);
    // 1 = one frame, 0 = end of file, -1 = error. Data stays valid until the next call.
    int next(const uint8_t** data, uint32_t* caplen, uint32_t* origLen, uint64_t* tsMicros,
             std::wstring& err);
    void close();
    uint64_t bytesRead() const { return offset_; }
    uint64_t fileSize() const { return size_; }

private:
    bool readAt(uint64_t off, void* dst, size_t len);
    bool readPcapHeader(std::wstring& err);
    bool readNgHeader(std::wstring& err);
    int nextPcap(uint32_t& caplen, uint32_t& origLen, uint64_t& ts, std::wstring& err);
    int nextNg(uint32_t& caplen, uint32_t& origLen, uint64_t& ts, std::wstring& err);

    FILE* f_ = nullptr;
    uint64_t size_ = 0;
    uint64_t offset_ = 0;
    PcapFileInfo info_;
    bool bigEndian_ = false;
    std::vector<uint8_t> buf_;
    std::vector<unsigned> ifPow_;
    std::vector<uint32_t> ifLink_;
};

}  // namespace pl
