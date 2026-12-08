#pragma once
#include <string>

namespace pl {

// Appends a timestamped line to PacketLens.log next to the executable.
// Used for start/stop/error diagnostics (not per-packet logging).
void LogLine(const std::wstring& text);
void LogLine(const std::string& text);

}  // namespace pl
