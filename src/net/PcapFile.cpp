#include "PcapFile.h"

#include <cstring>

namespace pl {
namespace {

constexpr uint32_t kNgShb = 0x0A0D0D0A;
constexpr uint32_t kNgIdb = 0x00000001;
constexpr uint32_t kNgEpb = 0x00000006;

uint16_t U16(const uint8_t* p, bool be) {
    return be ? static_cast<uint16_t>((p[0] << 8) | p[1])
              : static_cast<uint16_t>((p[1] << 8) | p[0]);
}

uint32_t U32(const uint8_t* p, bool be) {
    if (be) {
        return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
               (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
    }
    return (static_cast<uint32_t>(p[3]) << 24) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[1]) << 8) | static_cast<uint32_t>(p[0]);
}

uint64_t ToMicros(uint64_t ts, unsigned pow) {
    static const uint64_t kPow10[10] = {1ull, 10ull, 100ull, 1000ull, 10000ull,
                                        100000ull, 1000000ull, 10000000ull, 100000000ull,
                                        1000000000ull};
    if (pow >= 10) return ts;
    if (pow <= 6) return ts * kPow10[6 - pow];
    return ts / kPow10[pow - 6];
}

}  // namespace

PcapFileReader::~PcapFileReader() { close(); }

void PcapFileReader::close() {
    if (f_) {
        std::fclose(f_);
        f_ = nullptr;
    }
    size_ = 0;
    offset_ = 0;
    ifPow_.clear();
    ifLink_.clear();
}

bool PcapFileReader::readAt(uint64_t off, void* dst, size_t len) {
    if (off > size_ || size_ - off < len) return false;
    if (_fseeki64(f_, static_cast<__int64>(off), SEEK_SET) != 0) return false;
    return std::fread(dst, 1, len, f_) == len;
}

bool PcapFileReader::open(const std::wstring& path, PcapFileInfo& info, std::wstring& err) {
    close();
    err.clear();
    f_ = _wfopen(path.c_str(), L"rb");
    if (!f_) {
        err = L"无法打开文件：" + path;
        return false;
    }
    if (_fseeki64(f_, 0, SEEK_END) != 0) {
        err = L"无法读取文件大小";
        close();
        return false;
    }
    const long long sz = _ftelli64(f_);
    if (sz < 0) {
        err = L"无法读取文件大小";
        close();
        return false;
    }
    size_ = static_cast<uint64_t>(sz);
    if (size_ < 24) {
        err = L"文件太小，不是有效的抓包文件（至少需要 24 字节）";
        close();
        return false;
    }
    uint8_t magic[4] = {0, 0, 0, 0};
    if (!readAt(0, magic, 4)) {
        err = L"读取文件头失败";
        close();
        return false;
    }
    bool ok = false;
    if (magic[0] == 0x0A && magic[1] == 0x0D && magic[2] == 0x0D && magic[3] == 0x0A) {
        offset_ = 0;
        ok = readNgHeader(err);
    } else {
        ok = readPcapHeader(err);
    }
    if (!ok) {
        close();
        return false;
    }
    info = info_;
    return true;
}

bool PcapFileReader::readPcapHeader(std::wstring& err) {
    uint8_t hdr[24];
    if (!readAt(0, hdr, sizeof(hdr))) {
        err = L"读取 pcap 文件头失败";
        return false;
    }
    bool le = false;
    bool nano = false;
    if (hdr[0] == 0xD4 && hdr[1] == 0xC3 && hdr[2] == 0xB2 && hdr[3] == 0xA1) {
        le = true;
    } else if (hdr[0] == 0xA1 && hdr[1] == 0xB2 && hdr[2] == 0xC3 && hdr[3] == 0xD4) {
        le = false;
    } else if (hdr[0] == 0x4D && hdr[1] == 0x3C && hdr[2] == 0xB2 && hdr[3] == 0xA1) {
        le = true;
        nano = true;
    } else if (hdr[0] == 0xA1 && hdr[1] == 0xB2 && hdr[2] == 0x3C && hdr[3] == 0x4D) {
        le = false;
        nano = true;
    } else {
        err = L"不是 pcap / pcapng 文件（文件头标识不匹配）";
        return false;
    }
    bigEndian_ = !le;
    const uint16_t major = U16(hdr + 4, bigEndian_);
    const uint32_t snaplen = U32(hdr + 16, bigEndian_);
    const uint32_t link = U32(hdr + 20, bigEndian_);
    if (major != 2) {
        err = L"不支持的 pcap 版本（主版本号 " + std::to_wstring(major) + L"）";
        return false;
    }
    if (link != 1) {
        err = L"该文件链路类型不是以太网（linktype=" + std::to_wstring(link) + L"），暂不支持";
        return false;
    }
    info_.ng = false;
    info_.swapped = bigEndian_;
    info_.linkType = link;
    info_.snaplen = snaplen;
    info_.tsPow = nano ? 9 : 6;
    offset_ = 24;
    return true;
}

bool PcapFileReader::readNgHeader(std::wstring& err) {
    uint8_t head[12];
    if (!readAt(0, head, sizeof(head))) {
        err = L"读取 pcapng 文件头失败";
        return false;
    }
    if (U32(head + 8, false) == 0x1A2B3C4D) {
        bigEndian_ = false;
    } else if (U32(head + 8, true) == 0x1A2B3C4D) {
        bigEndian_ = true;
    } else {
        err = L"pcapng 段头字节序标记无效";
        return false;
    }
    info_.ng = true;
    info_.swapped = bigEndian_;
    info_.linkType = 0;
    info_.snaplen = 0;
    info_.tsPow = 6;
    ifPow_.clear();
    ifLink_.clear();
    offset_ = 0;
    return true;
}

int PcapFileReader::next(const uint8_t** data, uint32_t* caplen, uint32_t* origLen,
                         uint64_t* tsMicros, std::wstring& err) {
    err.clear();
    if (!f_) {
        err = L"文件未打开";
        return -1;
    }
    if (offset_ >= size_) return 0;
    uint32_t cap = 0;
    uint32_t orig = 0;
    uint64_t ts = 0;
    const int rc = info_.ng ? nextNg(cap, orig, ts, err) : nextPcap(cap, orig, ts, err);
    if (rc != 1) return rc;
    *data = buf_.data();
    *caplen = cap;
    *origLen = orig;
    *tsMicros = ts;
    return 1;
}

int PcapFileReader::nextPcap(uint32_t& caplen, uint32_t& origLen, uint64_t& ts,
                             std::wstring& err) {
    if (size_ - offset_ < 16) {
        offset_ = size_;
        return 0;
    }
    uint8_t rec[16];
    if (!readAt(offset_, rec, sizeof(rec))) {
        err = L"读取记录头失败（文件可能被截断）";
        return -1;
    }
    const uint32_t sec = U32(rec, bigEndian_);
    const uint32_t frac = U32(rec + 4, bigEndian_);
    const uint32_t cap = U32(rec + 8, bigEndian_);
    const uint32_t orig = U32(rec + 12, bigEndian_);
    if (cap == 0 || cap > 262144) {
        err = L"记录长度异常（caplen=" + std::to_wstring(cap) + L"），文件可能损坏";
        return -1;
    }
    if (orig < cap) {
        err = L"记录长度异常（原始长度小于捕获长度）";
        return -1;
    }
    if (size_ - offset_ - 16 < cap) {
        err = L"报文数据不完整（文件被截断）";
        return -1;
    }
    buf_.resize(cap);
    if (!readAt(offset_ + 16, buf_.data(), cap)) {
        err = L"读取报文数据失败";
        return -1;
    }
    offset_ += 16 + static_cast<uint64_t>(cap);
    caplen = cap;
    origLen = orig;
    ts = static_cast<uint64_t>(sec) * 1000000ull + ToMicros(frac, info_.tsPow);
    return 1;
}

int PcapFileReader::nextNg(uint32_t& caplen, uint32_t& origLen, uint64_t& ts,
                           std::wstring& err) {
    for (;;) {
        if (size_ - offset_ < 12) {
            if (size_ - offset_ == 0) return 0;
            err = L"pcapng 块不完整（文件被截断）";
            return -1;
        }
        uint8_t head[8];
        if (!readAt(offset_, head, sizeof(head))) {
            err = L"读取 pcapng 块头失败";
            return -1;
        }
        const uint32_t type = U32(head, bigEndian_);
        const uint32_t len = U32(head + 4, bigEndian_);
        if (len < 12 || (len % 4) != 0) {
            err = L"pcapng 块长度异常（" + std::to_wstring(len) + L"）";
            return -1;
        }
        if (size_ - offset_ < len) {
            err = L"pcapng 块超出文件长度（文件被截断）";
            return -1;
        }
        if (type == kNgShb) {
            uint8_t body[16];
            if (len < 28 || !readAt(offset_ + 8, body, sizeof(body))) {
                err = L"pcapng 段头损坏";
                return -1;
            }
            if (U32(body, false) == 0x1A2B3C4D) {
                bigEndian_ = false;
            } else if (U32(body, true) == 0x1A2B3C4D) {
                bigEndian_ = true;
            } else {
                err = L"pcapng 段头字节序标记无效";
                return -1;
            }
            ifPow_.clear();
            ifLink_.clear();
            offset_ += len;
            continue;
        }
        if (type == kNgIdb) {
            if (len < 20) {
                err = L"pcapng 接口描述块损坏";
                return -1;
            }
            uint8_t body[8];
            if (!readAt(offset_ + 8, body, sizeof(body))) {
                err = L"读取接口描述块失败";
                return -1;
            }
            const uint32_t link = U16(body, bigEndian_);
            const uint32_t snap = U32(body + 4, bigEndian_);
            unsigned pow = 6;
            uint64_t optOff = offset_ + 16;
            const uint64_t optEnd = offset_ + len - 4;
            while (optOff + 4 <= optEnd) {
                uint8_t oh[4];
                if (!readAt(optOff, oh, sizeof(oh))) break;
                const uint32_t code = U16(oh, bigEndian_);
                const uint32_t olen = U16(oh + 2, bigEndian_);
                if (code == 0 || olen == 0) break;
                if (optOff + 4 + olen > optEnd) break;
                if (code == 9 && olen == 1) {
                    uint8_t v = 0;
                    if (readAt(optOff + 4, &v, 1) && (v & 0x80) == 0) pow = v;
                }
                optOff += 4 + ((olen + 3u) & ~3u);
            }
            ifLink_.push_back(link);
            ifPow_.push_back(pow);
            if (info_.snaplen == 0) info_.snaplen = snap;
            offset_ += len;
            continue;
        }
        if (type == kNgEpb) {
            if (len < 32) {
                err = L"pcapng 报文块损坏";
                return -1;
            }
            const uint32_t bodyLen = len - 12;
            buf_.resize(bodyLen);
            if (!readAt(offset_ + 8, buf_.data(), bodyLen)) {
                err = L"读取 pcapng 报文失败";
                return -1;
            }
            const uint32_t ifId = U32(buf_.data(), bigEndian_);
            const uint32_t tsHigh = U32(buf_.data() + 4, bigEndian_);
            const uint32_t tsLow = U32(buf_.data() + 8, bigEndian_);
            const uint32_t cap = U32(buf_.data() + 12, bigEndian_);
            const uint32_t orig = U32(buf_.data() + 16, bigEndian_);
            if (ifId >= ifLink_.size()) {
                err = L"pcapng 报文引用了未定义的接口";
                return -1;
            }
            if (ifLink_[ifId] != 1) {
                err = L"该文件链路类型不是以太网（linktype=" +
                      std::to_wstring(ifLink_[ifId]) + L"），暂不支持";
                return -1;
            }
            if (cap == 0 || cap > 262144 || orig < cap) {
                err = L"pcapng 报文长度异常";
                return -1;
            }
            if (bodyLen < 20 + cap) {
                err = L"pcapng 报文数据不完整（文件被截断）";
                return -1;
            }
            std::memmove(buf_.data(), buf_.data() + 20, cap);
            buf_.resize(cap);
            const uint64_t raw = (static_cast<uint64_t>(tsHigh) << 32) | tsLow;
            ts = ToMicros(raw, ifPow_[ifId]);
            caplen = cap;
            origLen = orig;
            info_.linkType = 1;
            offset_ += len;
            return 1;
        }
        offset_ += len;
    }
}

}  // namespace pl
