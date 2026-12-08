#pragma once
#include <cstdint>
#include <string>

#include "../core/Addr.h"
#include <vector>

namespace pl {

struct FieldRow {
    int depth = 0;
    std::wstring name;
    std::wstring value;
};

// Decodes ethernet / VLAN / IPv4 / TCP / UDP into labelled fields.
std::vector<FieldRow> DecodeFrameDetail(const uint8_t* data, uint32_t caplen);

// Classic offset + hex + ASCII dump, at most 32 rows (512 bytes).
std::wstring HexDump(const uint8_t* data, uint32_t caplen);

// One label/value per line, indented by depth.
std::wstring DetailText(const std::vector<FieldRow>& rows);

}  // namespace pl
