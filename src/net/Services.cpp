#include "Services.h"

namespace pl {

namespace {

struct ServiceEntry {
    uint16_t port;
    uint8_t proto;
    const wchar_t* name;
};

const ServiceEntry kServices[] = {
    {20, 6, L"FTP-data"}, {21, 6, L"FTP"}, {22, 6, L"SSH"}, {23, 6, L"Telnet"},
    {25, 6, L"SMTP"}, {53, 17, L"DNS"}, {53, 6, L"DNS"}, {67, 17, L"DHCP"},
    {68, 17, L"DHCP"}, {69, 17, L"TFTP"}, {80, 6, L"HTTP"}, {110, 6, L"POP3"},
    {123, 17, L"NTP"}, {135, 6, L"MSRPC"}, {137, 17, L"NetBIOS"}, {138, 17, L"NetBIOS"},
    {139, 6, L"NetBIOS"}, {143, 6, L"IMAP"}, {161, 17, L"SNMP"}, {179, 6, L"BGP"},
    {389, 6, L"LDAP"}, {443, 6, L"HTTPS"}, {443, 17, L"QUIC"}, {445, 6, L"SMB"},
    {465, 6, L"SMTPS"}, {500, 17, L"IKE"}, {514, 17, L"Syslog"}, {587, 6, L"SMTP-sub"},
    {636, 6, L"LDAPS"}, {993, 6, L"IMAPS"}, {995, 6, L"POP3S"}, {1080, 6, L"SOCKS"},
    {1433, 6, L"MSSQL"}, {1521, 6, L"Oracle"}, {1723, 6, L"PPTP"}, {1883, 6, L"MQTT"},
    {2049, 6, L"NFS"}, {3306, 6, L"MySQL"}, {3389, 6, L"RDP"}, {3478, 17, L"STUN"},
    {5060, 17, L"SIP"}, {5222, 6, L"XMPP"}, {5353, 17, L"mDNS"}, {5432, 6, L"PostgreSQL"},
    {5355, 17, L"LLMNR"}, {5900, 6, L"VNC"}, {6379, 6, L"Redis"}, {8080, 6, L"HTTP-Alt"},
    {8443, 6, L"HTTPS-Alt"}, {11211, 6, L"Memcached"}, {27017, 6, L"MongoDB"}
};

}  // namespace

std::wstring ServiceName(uint16_t port, uint8_t proto) {
    for (const ServiceEntry& e : kServices) {
        if (e.port == port && (e.proto == proto || e.proto == 0)) return e.name;
    }
    return std::wstring();
}

std::wstring ServiceLabel(uint16_t port, uint8_t proto) {
    const std::wstring name = ServiceName(port, proto);
    if (!name.empty()) return name;
    return L":" + std::to_wstring(port);
}

}  // namespace pl
