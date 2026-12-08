#pragma once
#include <string>

namespace pl {

// Small helpers over HKCU\Software\PacketLens; failures are silent.
std::wstring GetPrefStr(const wchar_t* name);
void SetPrefStr(const wchar_t* name, const std::wstring& value);
int GetPrefInt(const wchar_t* name, int def);
void SetPrefInt(const wchar_t* name, int value);

}  // namespace pl
