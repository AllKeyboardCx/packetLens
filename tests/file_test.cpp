// Unit tests for the pcap/pcapng reader and the session table.
#include "../src/net/PcapFile.h"
#include "../src/net/FrameParser.h"
#include "../src/core/SessionTable.h"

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

struct Loaded {
    bool ok = false;
    std::wstring err;
    std::vector<pl::FrameInfo> frames;
};

Loaded LoadAll(const char* path) {
    Loaded out;
    pl::PcapFileReader reader;
    pl::PcapFileInfo info{};
    std::wstring err;
    const std::wstring wide(path, path + std::string(path).size());
    if (!reader.open(wide, info, err)) {
        out.err = err;
        return out;
    }
    for (;;) {
        const uint8_t* data = nullptr;
        uint32_t caplen = 0;
        uint32_t origLen = 0;
        uint64_t ts = 0;
        const int rc = reader.next(&data, &caplen, &origLen, &ts, err);
        if (rc == 0) break;
        if (rc < 0) {
            out.err = err;
            return out;
        }
        out.frames.push_back(pl::ParseEthernetFrame(data, caplen, origLen, ts));
    }
    out.ok = true;
    return out;
}

void CheckFixtures(const char* path) {
    const Loaded l = LoadAll(path);
    Check(l.ok, "fixture opens");
    if (!l.ok) {
        std::printf("  %s -> open/parse error\n", path);
        return;
    }
    Check(l.frames.size() == 3, "3 frames");
    if (l.frames.size() != 3) return;
    Check(l.frames[0].valid && l.frames[1].valid && l.frames[2].valid, "all frames parse as ipv4");
    Check(l.frames[0].tsMicros == 1700000000123456ull, "timestamp microseconds");
    Check(l.frames[1].tsMicros == 1700000000223456ull, "second timestamp");
    Check(l.frames[2].tsMicros == 1700000000323456ull, "third timestamp");
    Check(l.frames[0].proto == 6 && l.frames[1].proto == 6 && l.frames[2].proto == 17, "protocols tcp/tcp/udp");
    Check(l.frames[0].srcPort == 50000 && l.frames[0].dstPort == 443, "tcp ports");
    Check(l.frames[2].srcPort == 5353 && l.frames[2].dstPort == 53, "udp ports");
    Check(l.frames[0].origLen > 50, "frame length recorded");

    pl::SessionTable table;
    for (const pl::FrameInfo& f : l.frames) {
        table.add(f.src, f.srcPort, f.dst, f.dstPort, f.proto, f.origLen, f.tsMicros);
    }
    const std::vector<pl::SessionRow> rows = table.snapshot();
    Check(rows.size() == 2, "two sessions (tcp pair merged + udp)");
    Check(table.seen() == 2, "seen count");
    if (rows.size() == 2) {
        // sorted by packets desc: the tcp pair has 2 packets
        Check(rows[0].packets == 2 && rows[0].proto == 6, "tcp session has 2 packets");
        Check(rows[1].packets == 1 && rows[1].proto == 17, "udp session has 1 packet");
        Check(rows[0].bytes == l.frames[0].origLen + l.frames[1].origLen, "session byte sum");
        Check(rows[0].firstTs == l.frames[0].tsMicros, "session first timestamp");
        Check(rows[0].lastTs == l.frames[1].tsMicros, "session last timestamp");
        // normalization: A endpoint is the lower (ip, port) pair
        Check(rows[0].portA == 443, "lower port is endpoint A");
    }
}

void WriteFile(const char* path, const void* data, size_t size) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") != 0 || !f) return;
    fwrite(data, 1, size, f);
    fclose(f);
}

void CheckBadInputs() {
    const uint8_t junk[64] = {'h', 'e', 'l', 'l', 'o'};
    WriteFile("build/bad_text.pcap", junk, sizeof(junk));

    FILE* f = nullptr;
    if (fopen_s(&f, "tests/data/sample.pcap", "rb") == 0 && f) {
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
        if (got > 40) {
            std::vector<uint8_t> truncated(bytes.begin(), bytes.end() - 10);
            WriteFile("build/bad_truncated.pcap", truncated.data(), truncated.size());
        }
    }

    uint8_t raw[24] = {0xD4, 0xC3, 0xB2, 0xA1, 2, 0, 4, 0, 0, 0, 0, 0,
                       0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 101, 0, 0, 0};
    WriteFile("build/bad_linktype.pcap", raw, sizeof(raw));

    const char* cases[] = {"build/bad_text.pcap", "build/bad_truncated.pcap", "build/bad_linktype.pcap",
                           "tests/data/missing.pcap"};
    for (const char* path : cases) {
        pl::PcapFileReader reader;
        pl::PcapFileInfo info{};
        std::wstring err;
        const std::wstring wide(path, path + std::string(path).size());
        const bool opened = reader.open(wide, info, err);
        bool failed = !opened;
        if (opened) {
            for (int i = 0; i < 8; ++i) {
                const uint8_t* data = nullptr;
                uint32_t caplen = 0;
                uint32_t origLen = 0;
                uint64_t ts = 0;
                const int rc = reader.next(&data, &caplen, &origLen, &ts, err);
                if (rc <= 0) {
                    failed = rc < 0;
                    break;
                }
            }
        }
        Check(failed && !err.empty(), path);
        if (err.empty()) std::printf("  %s produced no error text\n", path);
    }
}

}  // namespace

int main() {
    CheckFixtures("tests/data/sample.pcap");
    CheckFixtures("tests/data/sample_be.pcap");
    CheckFixtures("tests/data/sample.pcapng");
    CheckBadInputs();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
