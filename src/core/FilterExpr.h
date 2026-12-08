#pragma once
#include <cstdint>
#include <string>

#include "Addr.h"
#include "SessionTable.h"

namespace pl::fx {

// Filter grammar has no parentheses, so multi-endpoint expressions rely on
// AND binding tighter than OR: "host A and port PA or host B and port PB".
std::wstring HostExpr(const IpAddr& ip);
std::wstring SessionExpr(const SessionRow& r);
std::wstring FrameExpr(const IpAddr& src, uint16_t sport, const IpAddr& dst, uint16_t dport);

// Maps one detail field to a filter term; empty when the field is not filterable.
std::wstring FieldFilter(const std::wstring& name, const std::wstring& value, uint8_t proto);

// BPF accepts parentheses; IPv6 hosts need the ip6 qualifier.
std::wstring BpfHost(const IpAddr& ip);
std::wstring SessionBpf(const SessionRow& r);
std::wstring FrameBpf(const IpAddr& src, uint16_t sport, const IpAddr& dst, uint16_t dport);

}  // namespace pl::fx
