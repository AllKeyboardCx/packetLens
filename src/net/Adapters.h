#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pl {

struct Adapter {
    std::wstring name;          // friendly name, e.g. WLAN
    std::wstring description;   // driver description
    std::string guid;           // {GUID}
    std::string device;         // Npcap device name
    std::vector<uint32_t> ipv4; // host byte order
    std::wstring ipText;
    uint32_t ifIndex = 0;
    bool up = false;
    bool loopback = false;
};

std::vector<Adapter> EnumerateAdapters();

}  // namespace pl
