// JSON summary export (auto-stop path).
#include "../src/core/SummaryExport.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int gChecks = 0;
int gFail = 0;

void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

std::string ReadAll(const wchar_t* path) {
    FILE* f = _wfopen(path, L"rb");
    if (!f) return std::string();
    std::string out;
    char buf[1024];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace

int main() {
    pl::SummaryInput in;
    in.mode = L"live";
    in.adapter = L"WLAN";
    in.filter = L"tcp port 443";
    in.durationSec = 12.5;
    in.packets = 1234;
    in.bytes = 567890;
    in.upBytes = 111;
    in.downBytes = 222;
    in.tcp = 1000;
    in.udp = 200;
    in.other = 34;
    in.topApps.push_back(pl::SummaryApp{L"msedge.exe", 900, 400000});
    in.topApps.push_back(pl::SummaryApp{L"quote\"back\\slash", 1, 2});
    in.topSessions.push_back(pl::SummarySession{L"1.2.3.4:443", L"5.6.7.8:5555", L"TCP", 10, 6000});

    const std::wstring path = L"build/summary_test.json";
    std::wstring err;
    Check(pl::WriteSummaryJson(path, in, err), "write summary json");
    const std::string body = ReadAll(path.c_str());
    Check(!body.empty(), "summary file not empty");
    Check(body.rfind("{", 0) == 0, "json starts with brace");
    Check(body.find("\"tool\": \"PacketLens\"") != std::string::npos, "tool field");
    Check(body.find("\"duration_seconds\": 12.500") != std::string::npos, "duration formatted");
    Check(body.find("\"packets\": 1234") != std::string::npos, "packets field");
    Check(body.find("quote\\\"back\\\\slash") != std::string::npos, "quotes and backslashes escaped");
    Check(body.find("msedge.exe") != std::string::npos, "top app name");
    Check(body.find("1.2.3.4:443") != std::string::npos, "top session endpoint");
    Check(body.find("\"top_sessions\"") != std::string::npos, "top_sessions key");

    const std::wstring def = pl::DefaultSummaryPath();
    Check(!def.empty(), "default summary path");
    Check(def.size() > 5 && def.substr(def.size() - 5) == L".json", "default path is json");

    // Empty path must fail with a message instead of silently succeeding.
    std::wstring err2;
    Check(!pl::WriteSummaryJson(L"", in, err2) && !err2.empty(), "empty path rejected");

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
