#include "../src/core/CsvExport.h"
#include "../src/core/Filter.h"
#include <cstdio>
#include <string>
#include <vector>

using namespace pl;

namespace {

int gPass = 0;
int gFail = 0;

void Check(bool condition, const char* what) {
    if (condition) {
        ++gPass;
    } else {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

StoredFrame Make(uint8_t proto, uint32_t src, uint32_t dst, uint16_t sport, uint16_t dport, uint32_t len, bool up) {
    StoredFrame f;
    f.proto = proto;
    f.src = IpAddr::V4(src);
    f.dst = IpAddr::V4(dst);
    f.srcPort = sport;
    f.dstPort = dport;
    f.len = len;
    f.outbound = up ? 1 : 0;
    f.tsMicros = 1765000000000000ull;
    return f;
}

bool Matches(const wchar_t* expr, const StoredFrame& frame) {
    FrameFilter filter;
    std::wstring error;
    if (!filter.parse(expr, error)) {
        std::printf("unexpected parse error for %ls: %ls\n", expr, error.c_str());
        return false;
    }
    return filter.match(frame);
}

bool Rejects(const wchar_t* expr) {
    FrameFilter filter;
    std::wstring error;
    const bool ok = filter.parse(expr, error);
    if (ok) std::printf("expected rejection for %ls\n", expr);
    if (ok || error.empty()) return false;
    return true;
}

}  // namespace

int main() {
    const uint32_t ipA = 0x0A000001;  // 10.0.0.1
    const uint32_t ipB = 0x0A000002;  // 10.0.0.2
    const uint32_t ipC = 0x08080808;  // 8.8.8.8

    const StoredFrame tcp = Make(6, ipA, ipB, 1234, 443, 60, true);
    const StoredFrame udp = Make(17, ipB, ipA, 53, 5555, 74, false);
    const StoredFrame icmp = Make(1, ipA, ipC, 0, 0, 98, true);
    const StoredFrame big = Make(6, ipA, ipB, 5000, 80, 1500, false);

    Check(Matches(L"", tcp), "empty filter matches tcp");
    Check(Matches(L"", udp), "empty filter matches udp");
    Check(Matches(L"tcp", tcp), "tcp matches tcp");
    Check(!Matches(L"tcp", udp), "tcp rejects udp");
    Check(Matches(L"udp", udp), "udp matches udp");
    Check(Matches(L"icmp", icmp), "icmp matches icmp");
    Check(!Matches(L"other", icmp), "other rejects icmp");
    Check(Matches(L"other", Make(47, ipA, ipB, 0, 0, 70, true)), "other matches gre");

    Check(Matches(L"udp port 53", udp), "udp port 53 matches dns");
    Check(!Matches(L"udp port 53", tcp), "udp port 53 rejects tcp");
    Check(Matches(L"port 443", tcp), "port 443 matches either side");
    Check(Matches(L"sport 1234", tcp), "sport matches source");
    Check(!Matches(L"dport 1234", tcp), "dport rejects source");

    Check(Matches(L"host 10.0.0.2", tcp), "host matches destination");
    Check(Matches(L"host 10.0.0.2", udp), "host matches source");
    Check(!Matches(L"host 10.0.0.2", icmp), "host rejects other address");
    Check(Matches(L"src 10.0.0.1", tcp), "src matches source");
    Check(!Matches(L"src 10.0.0.1", udp), "src rejects destination");

    Check(Matches(L"up", tcp), "up matches outbound");
    Check(!Matches(L"up", udp), "up rejects inbound");
    Check(Matches(L"dir=down", udp), "dir=down matches inbound");
    Check(Matches(L"down", udp), "down matches inbound");

    Check(!Matches(L"len>1000", tcp), "len>1000 rejects small");
    Check(Matches(L"len>1000", big), "len>1000 matches big");
    Check(Matches(L"len<=60", tcp), "len<=60 matches 60");
    Check(Matches(L"len=74", udp), "len=74 matches");

    Check(Matches(L"tcp or icmp", tcp), "or matches first group");
    Check(Matches(L"tcp or icmp", icmp), "or matches second group");
    Check(!Matches(L"tcp or icmp", udp), "or rejects neither");
    Check(Matches(L"tcp || icmp", icmp), "double pipe works like or");
    Check(!Matches(L"tcp udp", tcp), "same-group conflict matches nothing");

    Check(Rejects(L"fop"), "unknown token rejected");
    Check(Rejects(L"host 1.2.3"), "bad ipv4 rejected");
    Check(Rejects(L"port 99999"), "port range rejected");
    Check(Rejects(L"len>abc"), "bad length rejected");
    Check(Rejects(L"or tcp"), "leading or rejected");
    Check(Rejects(L"tcp or"), "trailing or rejected");

    const std::vector<StoredFrame> rows = {tcp, udp, icmp};
    const std::wstring path = L"build/test_export.csv";
    std::wstring err;
    Check(WriteFramesCsv(path, rows, err), "csv write succeeds");

    FILE* file = nullptr;
    if (::_wfopen_s(&file, path.c_str(), L"rb") == 0 && file) {
        std::fseek(file, 0, SEEK_END);
        const long size = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        std::string content(static_cast<size_t>(size), '\0');
        std::fread(content.data(), 1, content.size(), file);
        std::fclose(file);

        Check(content.size() > 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
                  static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF,
              "csv has utf-8 bom");
        Check(content.find("time,direction,src_ip,src_port,dst_ip,dst_port,protocol,length") != std::string::npos,
              "csv has header");
        size_t lines = 0;
        for (char c : content) {
            if (c == '\n') ++lines;
        }
        Check(lines == 4, "csv has header + 3 rows");
        Check(content.find(",up,10.0.0.1,1234,10.0.0.2,443,TCP,60") != std::string::npos, "csv row content");
    } else {
        Check(false, "csv readable");
    }

    std::printf("\n%d passed, %d failed\n", gPass, gFail);
    return gFail == 0 ? 0 : 1;
}
