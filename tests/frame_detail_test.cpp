// Unit tests for the frame detail decoder and the payload ring.
#include "../src/net/FrameDetail.h"
#include "../src/core/PayloadStore.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

bool HasField(const std::vector<pl::FieldRow>& rows, const wchar_t* name, const wchar_t* value) {
    for (const pl::FieldRow& r : rows) {
        if (r.name == name && r.value == value) return true;
    }
    return false;
}

bool HasFieldName(const std::vector<pl::FieldRow>& rows, const wchar_t* name) {
    for (const pl::FieldRow& r : rows) {
        if (r.name == name) return true;
    }
    return false;
}

std::vector<uint8_t> TcpFrame(bool vlan) {
    std::vector<uint8_t> f;
    const uint8_t dst[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    const uint8_t src[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    f.insert(f.end(), dst, dst + 6);
    f.insert(f.end(), src, src + 6);
    if (vlan) {
        f.push_back(0x81); f.push_back(0x00);
        f.push_back(0x00); f.push_back(0x64);   // VID 100
        f.push_back(0x08); f.push_back(0x00);
    } else {
        f.push_back(0x08); f.push_back(0x00);
    }
    const uint8_t ip[20] = {0x45, 0x00, 0x00, 0x28, 0x12, 0x34, 0x00, 0x00, 0x40, 0x06,
                            0x00, 0x00, 192, 168, 1, 5, 93, 184, 216, 34};
    f.insert(f.end(), ip, ip + 20);
    const uint8_t tcp[20] = {0x01, 0xBB, 0xC9, 0x3B, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
                             0x00, 0x00, 0x50, 0x02, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00};
    f.insert(f.end(), tcp, tcp + 20);
    return f;
}

}  // namespace

int main() {
    // Plain IPv4 + TCP.
    const std::vector<uint8_t> frame = TcpFrame(false);
    const std::vector<pl::FieldRow> rows = pl::DecodeFrameDetail(frame.data(), static_cast<uint32_t>(frame.size()));
    Check(HasField(rows, L"目的 MAC", L"00:11:22:33:44:55"), "ethernet dst mac");
    Check(HasField(rows, L"源 MAC", L"AA:BB:CC:DD:EE:FF"), "ethernet src mac");
    Check(HasField(rows, L"目的地址", L"93.184.216.34"), "ipv4 dst");
    Check(HasField(rows, L"源端口", L"443"), "tcp sport");
    Check(HasField(rows, L"目的端口", L"51515"), "tcp dport");
    Check(HasField(rows, L"标志", L"SYN"), "tcp flags");
    Check(HasFieldName(rows, L"TCP"), "tcp section");

    // VLAN tagged frame.
    const std::vector<uint8_t> vframe = TcpFrame(true);
    const std::vector<pl::FieldRow> vrows =
        pl::DecodeFrameDetail(vframe.data(), static_cast<uint32_t>(vframe.size()));
    Check(HasField(vrows, L"802.1Q VLAN", L"VID 100"), "vlan vid");
    Check(HasField(vrows, L"源地址", L"192.168.1.5"), "vlan inner ipv4");

    // Truncated frame must not crash.
    const std::vector<pl::FieldRow> shortRows = pl::DecodeFrameDetail(vframe.data(), 10);
    Check(!shortRows.empty(), "short frame yields a row");

    // Hex dump layout.
    const std::wstring dump = pl::HexDump(frame.data(), static_cast<uint32_t>(frame.size()));
    Check(dump.find(L"0000  00 11 22 33 44 55 AA BB CC DD EE FF 08 00 45 00") != std::wstring::npos,
          "hex dump first row");
    Check(dump.find(L"00A0") == std::wstring::npos, "hex dump stops at caplen");

    // Payload ring keeps the most recent entries and drops the oldest.
    pl::PayloadStore store;
    std::vector<uint8_t> bytes = {1, 2, 3, 4};
    store.put(1, bytes.data(), static_cast<uint32_t>(bytes.size()), 60);
    pl::PayloadEntry got;
    Check(store.get(1, got) && got.caplen == 4 && got.origLen == 60 && got.bytes[2] == 3, "payload get");
    Check(!store.get(2, got), "payload miss");
    store.clear();
    Check(!store.get(1, got), "payload clear");

    for (uint64_t i = 1; i <= pl::PayloadStore::kMaxEntries + 1; ++i) {
        store.put(i, bytes.data(), static_cast<uint32_t>(bytes.size()), 60);
    }
    Check(!store.get(1, got), "oldest payload evicted");
    Check(store.get(pl::PayloadStore::kMaxEntries + 1, got), "newest payload kept");
    Check(store.size() == pl::PayloadStore::kMaxEntries, "payload entry count bounded");
    Check(store.oldestSeq() == 2, "oldest seq tracked");

    // Full caplen is kept (needed for faithful pcap export).
    std::vector<uint8_t> big(2000, 0x5A);
    store.put(999999, big.data(), static_cast<uint32_t>(big.size()), static_cast<uint32_t>(big.size()));
    Check(store.get(999999, got) && got.caplen == 2000 && got.bytes.size() == 2000, "payload keeps full caplen");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
