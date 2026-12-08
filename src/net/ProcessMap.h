#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

namespace pl {

struct AppInfo {
    uint32_t pid = 0;
    std::wstring name;
    uint64_t packets = 0;
    uint64_t bytes = 0;
};

// Maps local (proto, ip, port) connections to the owning process.
class ProcessMap {
public:
    void refresh();  // rebuild from the TCP/UDP owner tables
    bool pidFor(uint8_t proto, uint32_t ip, uint16_t port, uint32_t& pid) const;
    std::wstring nameOf(uint32_t pid) const;
    void resolvePids();
    size_t connections() const { return conns_.size(); }
    size_t names() const { return names_.size(); }
    size_t tcpRows() const { return tcpRows_; }
    size_t udpRows() const { return udpRows_; }

private:
    std::unordered_map<uint64_t, uint32_t> conns_;
    std::unordered_map<uint32_t, std::wstring> names_;
    size_t tcpRows_ = 0;
    size_t udpRows_ = 0;
};

}  // namespace pl
