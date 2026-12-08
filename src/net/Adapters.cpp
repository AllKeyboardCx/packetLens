#include "Adapters.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <algorithm>
#include <cstdio>

namespace pl {

namespace {
std::wstring JoinIps(const std::vector<uint32_t>& ips) {
    if (ips.empty()) return L"无 IPv4";
    std::wstring out;
    for (size_t i = 0; i < ips.size(); ++i) {
        const uint32_t ip = ips[i];
        wchar_t buf[32];
        std::swprintf(buf, 32, L"%u.%u.%u.%u", (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
        if (i) out += L", ";
        out += buf;
    }
    return out;
}
}  // namespace

std::vector<Adapter> EnumerateAdapters() {
    std::vector<Adapter> result;

    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG size = 32 * 1024;
    std::vector<unsigned char> buffer(size);

    ULONG rc = ::GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                      reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        rc = ::GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                    reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    if (rc != NO_ERROR) return result;

    for (IP_ADAPTER_ADDRESSES* item = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); item;
         item = item->Next) {
        Adapter ad;
        ad.name = item->FriendlyName ? item->FriendlyName : L"(未命名)";
        ad.description = item->Description ? item->Description : L"";
        ad.ifIndex = item->IfIndex;
        ad.up = item->OperStatus == IfOperStatusUp;
        ad.loopback = item->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
        if (item->AdapterName) ad.guid = item->AdapterName;
        ad.device = ad.loopback ? std::string("\\Device\\NPF_Loopback") : std::string("\\Device\\NPF_") + ad.guid;

        for (IP_ADAPTER_UNICAST_ADDRESS* ua = item->FirstUnicastAddress; ua; ua = ua->Next) {
            if (!ua->Address.lpSockaddr) continue;
            if (ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            auto* sa = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
            ad.ipv4.push_back(ntohl(sa->sin_addr.s_addr));
        }
        ad.ipText = JoinIps(ad.ipv4);
        result.push_back(std::move(ad));
    }

    std::stable_sort(result.begin(), result.end(), [](const Adapter& a, const Adapter& b) {
        const int sa = (a.up && !a.ipv4.empty()) ? 0 : 1;
        const int sb = (b.up && !b.ipv4.empty()) ? 0 : 1;
        if (sa != sb) return sa < sb;
        return a.name < b.name;
    });
    return result;
}

}  // namespace pl
