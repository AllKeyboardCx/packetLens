#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pl {

struct SummaryApp {
    std::wstring name;
    uint64_t packets = 0;
    uint64_t bytes = 0;
};

struct SummarySession {
    std::wstring a;
    std::wstring b;
    std::wstring proto;
    uint64_t packets = 0;
    uint64_t bytes = 0;
};

struct SummaryInput {
    std::wstring mode;
    std::wstring adapter;
    std::wstring filter;
    double durationSec = 0.0;
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t upBytes = 0;
    uint64_t downBytes = 0;
    uint64_t tcp = 0;
    uint64_t udp = 0;
    uint64_t other = 0;
    std::vector<SummaryApp> topApps;
    std::vector<SummarySession> topSessions;
};

// Roughly Documents\PacketLens\summary-YYYYMMDD-HHMMSS.json
std::wstring DefaultSummaryPath();

bool WriteSummaryJson(const std::wstring& path, const SummaryInput& in, std::wstring& err);

// Tries Documents\PacketLens first, then the exe directory (e.g. when the
// profile folder is read-only). Reports the path actually written.
bool WriteSummaryWithFallback(const SummaryInput& in, std::wstring& outPath, std::wstring& err);

}  // namespace pl
