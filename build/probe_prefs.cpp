#include <windows.h>
#include <cstdio>
int main() {
  HKEY key = nullptr;
  LSTATUS rc = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PacketLens", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
  std::printf("create=%ld key=%p\n", (long)rc, (void*)key);
  if (rc == ERROR_SUCCESS) {
    const wchar_t* v = L"probe-value";
    LSTATUS w = RegSetValueExW(key, L"probe_str", 0, REG_SZ, (const BYTE*)v, (DWORD)((wcslen(v)+1)*sizeof(wchar_t)));
    std::printf("setstr=%ld\n", (long)w);
    RegCloseKey(key);
  }
  DWORD bytes = 0;
  LSTATUS q = RegGetValueW(HKEY_CURRENT_USER, L"Software\\PacketLens", L"probe_str", RRF_RT_REG_SZ, nullptr, nullptr, &bytes);
  std::printf("query=%ld bytes=%lu\n", (long)q, (unsigned long)bytes);
  return 0;
}
