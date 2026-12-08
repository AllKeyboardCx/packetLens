#pragma once
#include <cstdint>
#include <string>

namespace pl {

// Common IANA service names for the ports a desktop capture is likely to see.
// proto: 6 = TCP, 17 = UDP, 0 = either.
std::wstring ServiceName(uint16_t port, uint8_t proto);
std::wstring ServiceLabel(uint16_t port, uint8_t proto);

}  // namespace pl
