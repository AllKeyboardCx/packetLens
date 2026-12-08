#include "PcapWriter.h"

#include <cstring>

namespace pl {

namespace {

void Put32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16);
    p[3] = static_cast<uint8_t>(v >> 24);
}

}  // namespace

PcapWriter::~PcapWriter() { close(); }

bool PcapWriter::open(const std::wstring& path, std::wstring& err) {
    close();
    if (::_wfopen_s(&f_, path.c_str(), L"wb") != 0 || !f_) {
        err = L"无法创建 pcap 文件";
        return false;
    }
    uint8_t hdr[24] = {};
    Put32(hdr + 0, 0xA1B2C3D4u);
    hdr[4] = 2;
    hdr[6] = 4;
    Put32(hdr + 16, 65535u);
    Put32(hdr + 20, 1u);
    if (std::fwrite(hdr, 1, sizeof(hdr), f_) != sizeof(hdr)) {
        err = L"写入 pcap 头失败";
        close();
        return false;
    }
    frames_ = 0;
    return true;
}

bool PcapWriter::write(uint64_t tsMicros, const uint8_t* data, uint32_t caplen, uint32_t origLen,
                       std::wstring& err) {
    if (!f_) {
        err = L"pcap 文件未打开";
        return false;
    }
    const uint32_t sec = static_cast<uint32_t>(tsMicros / 1000000ull);
    const uint32_t usec = static_cast<uint32_t>(tsMicros % 1000000ull);
    uint8_t rec[16];
    Put32(rec + 0, sec);
    Put32(rec + 4, usec);
    Put32(rec + 8, caplen);
    Put32(rec + 12, origLen);
    if (std::fwrite(rec, 1, sizeof(rec), f_) != sizeof(rec) ||
        (caplen > 0 && std::fwrite(data, 1, caplen, f_) != caplen)) {
        err = L"写入 pcap 帧失败";
        return false;
    }
    ++frames_;
    return true;
}

bool PcapWriter::close() {
    if (!f_) return true;
    const bool ok = std::fclose(f_) == 0;
    f_ = nullptr;
    return ok;
}

}  // namespace pl
