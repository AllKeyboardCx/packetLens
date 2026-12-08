#pragma once
#include <cstdint>
#include <string>

namespace pl {

std::wstring FormatBytes(uint64_t bytes);          // 1.24 MB
std::wstring FormatRate(double bytesPerSec);       // 1.24 MB/s
std::wstring FormatCount(uint64_t v);              // 12,345
std::wstring FormatClockMs(int64_t millisTotal);   // 12:34:56.789

}  // namespace pl
