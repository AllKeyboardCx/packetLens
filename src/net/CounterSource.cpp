#include "CounterSource.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>

namespace pl {

bool CounterSource::open(uint32_t ifIndex, std::wstring& err) {
    MIB_IF_TABLE2* table = nullptr;
    if (::GetIfTable2(&table) != NO_ERROR || !table) {
        err = L"GetIfTable2 失败";
        return false;
    }
    bool found = false;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        if (table->Table[i].InterfaceIndex == ifIndex) {
            found = true;
            break;
        }
    }
    ::FreeMibTable(table);
    if (!found) {
        err = L"未找到对应的网络接口";
        return false;
    }
    ifIndex_ = ifIndex;
    err.clear();
    return true;
}

bool CounterSource::sample(uint64_t& inOctets, uint64_t& outOctets, std::wstring& err) {
    MIB_IF_TABLE2* table = nullptr;
    if (::GetIfTable2(&table) != NO_ERROR || !table) {
        err = L"读取接口计数器失败";
        return false;
    }
    bool ok = false;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        if (table->Table[i].InterfaceIndex == ifIndex_) {
            inOctets = table->Table[i].InOctets;
            outOctets = table->Table[i].OutOctets;
            ok = true;
            break;
        }
    }
    ::FreeMibTable(table);
    if (!ok) err = L"接口计数器不可用";
    return ok;
}

}  // namespace pl
