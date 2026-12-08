#include "Prefs.h"

#include <windows.h>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace pl {

namespace {

constexpr const wchar_t* kKey = L"Software\\PacketLens";

// Session fallback when the registry is not writable (sandboxed runs).
std::mutex gMu;
std::unordered_map<std::wstring, std::wstring> gStr;
std::unordered_map<std::wstring, int> gInt;

}  // namespace

std::wstring GetPrefStr(const wchar_t* name) {
    {
        std::lock_guard<std::mutex> lock(gMu);
        const auto it = gStr.find(name);
        if (it != gStr.end()) return it->second;
    }
    DWORD bytes = 0;
    if (::RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS ||
        bytes == 0) {
        return std::wstring();
    }
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 1, 0);
    DWORD got = bytes;
    if (::RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, buf.data(), &got) != ERROR_SUCCESS) {
        return std::wstring();
    }
    return std::wstring(buf.data());
}

void SetPrefStr(const wchar_t* name, const std::wstring& value) {
    {
        std::lock_guard<std::mutex> lock(gMu);
        gStr[name] = value;
    }
    HKEY key = nullptr;
    if (::RegCreateKeyExW(HKEY_CURRENT_USER, kKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    ::RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    ::RegCloseKey(key);
}

int GetPrefInt(const wchar_t* name, int def) {
    {
        std::lock_guard<std::mutex> lock(gMu);
        const auto it = gInt.find(name);
        if (it != gInt.end()) return it->second;
    }
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    if (::RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &value, &bytes) != ERROR_SUCCESS) {
        return def;
    }
    return static_cast<int>(value);
}

void SetPrefInt(const wchar_t* name, int value) {
    {
        std::lock_guard<std::mutex> lock(gMu);
        gInt[name] = value;
    }
    HKEY key = nullptr;
    if (::RegCreateKeyExW(HKEY_CURRENT_USER, kKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return;
    }
    const DWORD v = static_cast<DWORD>(value);
    ::RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
    ::RegCloseKey(key);
}

}  // namespace pl
