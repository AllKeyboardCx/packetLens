#include "ProcessMap.h"

#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <vector>

namespace pl {
namespace {

uint64_t ConnKey(uint8_t proto, uint32_t ip, uint16_t port) {
    return (static_cast<uint64_t>(proto) << 48) | (static_cast<uint64_t>(ip) << 16) | port;
}

std::wstring ImageNameFor(uint32_t pid) {
    std::wstring out;
    HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return out;
    wchar_t path[MAX_PATH * 2] = L"";
    DWORD n = static_cast<DWORD>(sizeof(path) / sizeof(path[0]));
    if (::QueryFullProcessImageNameW(h, 0, path, &n)) {
        const std::wstring full(path, n);
        const size_t slash = full.find_last_of(L"\\");
        out = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
    }
    ::CloseHandle(h);
    return out;
}

}  // namespace

void ProcessMap::refresh() {
    conns_.clear();
    names_.clear();
    tcpRows_ = 0;
    udpRows_ = 0;

    HANDLE snap = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (::Process32FirstW(snap, &pe)) {
            do {
                names_.emplace(pe.th32ProcessID, std::wstring(pe.szExeFile));
            } while (::Process32NextW(snap, &pe));
        }
        ::CloseHandle(snap);
    }

    DWORD size = 0;
    if (::GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) ==
        ERROR_INSUFFICIENT_BUFFER) {
        std::vector<uint8_t> buffer(size);
        if (::GetExtendedTcpTable(buffer.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) ==
            NO_ERROR) {
            auto* table = reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(buffer.data());
            tcpRows_ = table->dwNumEntries;
            for (DWORD i = 0; i < table->dwNumEntries; ++i) {
                const MIB_TCPROW_OWNER_PID& row = table->table[i];
                if (row.dwState == MIB_TCP_STATE_LISTEN) continue;
                conns_[ConnKey(6, ntohl(row.dwLocalAddr), ntohs(static_cast<u_short>(row.dwLocalPort)))] =
                    row.dwOwningPid;
            }
        }
    }

    size = 0;
    if (::GetExtendedUdpTable(nullptr, &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) ==
        ERROR_INSUFFICIENT_BUFFER) {
        std::vector<uint8_t> buffer(size);
        if (::GetExtendedUdpTable(buffer.data(), &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
            auto* table = reinterpret_cast<PMIB_UDPTABLE_OWNER_PID>(buffer.data());
            udpRows_ = table->dwNumEntries;
            for (DWORD i = 0; i < table->dwNumEntries; ++i) {
                const MIB_UDPROW_OWNER_PID& row = table->table[i];
                conns_[ConnKey(17, ntohl(row.dwLocalAddr), ntohs(static_cast<u_short>(row.dwLocalPort)))] =
                    row.dwOwningPid;
            }
        }
    }
}

std::wstring ProcessMap::nameOf(uint32_t pid) const {
    const auto it = names_.find(pid);
    return it == names_.end() ? std::wstring() : it->second;
}

void ProcessMap::resolvePids() {
    for (const auto& kv : conns_) {
        const uint32_t pid = kv.second;
        if (pid == 0 || names_.count(pid)) continue;
        const std::wstring name = ImageNameFor(pid);
        if (!name.empty()) names_.emplace(pid, name);
    }
}

bool ProcessMap::pidFor(uint8_t proto, uint32_t ip, uint16_t port, uint32_t& pid) const {
    const auto it = conns_.find(ConnKey(proto, ip, port));
    if (it == conns_.end() || it->second == 0) return false;
    pid = it->second;
    return true;
}

}  // namespace pl
