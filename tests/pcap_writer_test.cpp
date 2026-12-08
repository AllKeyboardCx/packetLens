#include <cstdio>
#include <string>
#include <vector>

#include "../src/core/PcapWriter.h"
#include "../src/core/PcapExport.h"
#include "../src/net/PcapFile.h"

static int gChecks = 0;
static int gFail = 0;

static void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

int main() {
    const std::wstring path = L"build/tmp_pcap_writer.pcap";
    std::wstring err;
    {
        pl::PcapWriter w;
        Check(w.open(path, err), "open writer");
        std::vector<uint8_t> a(60, 0x11);
        std::vector<uint8_t> b(1514, 0x22);
        std::vector<uint8_t> c(42, 0x33);
        Check(w.write(1700000000123456ull, a.data(), 60, 60, err), "write frame 1");
        Check(w.write(1700000000999999ull, b.data(), 1514, 1514, err), "write frame 2");
        Check(w.write(1700000001000000ull, c.data(), 42, 42, err), "write frame 3");
        Check(w.close(), "close writer");
    }
    {
        pl::PcapFileReader rd;
        pl::PcapFileInfo info{};
        Check(rd.open(path, info, err), "reader opens written file");
        Check(!info.ng && info.linkType == 1, "classic pcap linktype ethernet");
        const uint8_t* data = nullptr;
        uint32_t caplen = 0;
        uint32_t origLen = 0;
        uint64_t ts = 0;
        Check(rd.next(&data, &caplen, &origLen, &ts, err) == 1 && caplen == 60 && origLen == 60 &&
                  ts == 1700000000123456ull, "frame 1 round trip");
        Check(data && data[0] == 0x11 && data[59] == 0x11, "frame 1 bytes intact");
        Check(rd.next(&data, &caplen, &origLen, &ts, err) == 1 && caplen == 1514 && ts == 1700000000999999ull,
              "frame 2 round trip");
        Check(rd.next(&data, &caplen, &origLen, &ts, err) == 1 && caplen == 42 && ts == 1700000001000000ull,
              "frame 3 round trip");
        Check(rd.next(&data, &caplen, &origLen, &ts, err) == 0, "reader hits eof");
        rd.close();
    }
    {
        const std::wstring empty = L"build/tmp_pcap_empty.pcap";
        pl::PcapWriter w;
        Check(w.open(empty, err), "open empty writer");
        Check(w.close(), "close empty writer");
        pl::PcapFileReader rd;
        pl::PcapFileInfo info{};
        Check(rd.open(empty, info, err), "reader opens header-only file");
        const uint8_t* data = nullptr;
        uint32_t caplen = 0;
        uint32_t origLen = 0;
        uint64_t ts = 0;
        Check(rd.next(&data, &caplen, &origLen, &ts, err) == 0, "header-only file has no frames");
        rd.close();
        ::_wremove(empty.c_str());
    }
    {
        pl::PcapWriter w;
        Check(!w.write(1, nullptr, 0, 0, err), "write without open fails");
        Check(w.open(L"Z:\\no_such_dir\\x.pcap", err) == false, "invalid path rejected");
    }

    // Filtered export helper: evicted payloads are skipped, order stays chronological.
    {
        const std::wstring path2 = L"build/tmp_pcap_export.pcap";
        pl::PayloadStore store;
        const uint8_t p1[3] = {1, 2, 3};
        const uint8_t p2[2] = {9, 8};
        store.put(10, p1, 3, 3);
        store.put(11, p2, 2, 2);
        pl::StoredFrame f10;
        f10.seq = 10;
        f10.tsMicros = 5000;
        f10.len = 3;
        pl::StoredFrame f11 = f10;
        f11.seq = 11;
        f11.tsMicros = 6000;
        f11.len = 2;
        pl::StoredFrame f12 = f10;
        f12.seq = 12;
        f12.tsMicros = 7000;
        f12.len = 3;
        std::vector<pl::StoredFrame> newestFirst = {f12, f11, f10};
        pl::PcapWriter w2;
        Check(w2.open(path2, err), "open export writer");
        size_t skipped = 0;
        const size_t wrote = pl::WritePcapFrames(w2, newestFirst, store, &skipped, err);
        Check(w2.close(), "close export writer");
        Check(wrote == 2 && skipped == 1, "export counted written and skipped");
        pl::PcapFileReader rd2;
        pl::PcapFileInfo info2{};
        Check(rd2.open(path2, info2, err), "read exported file");
        const uint8_t* data2 = nullptr;
        uint32_t caplen2 = 0;
        uint32_t origLen2 = 0;
        uint64_t ts2 = 0;
        Check(rd2.next(&data2, &caplen2, &origLen2, &ts2, err) == 1 && ts2 == 5000 && caplen2 == 3, "export first frame");
        Check(rd2.next(&data2, &caplen2, &origLen2, &ts2, err) == 1 && ts2 == 6000 && data2[0] == 9, "export second frame");
        rd2.close();
        ::_wremove(path2.c_str());
    }

    ::_wremove(path.c_str());
    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
