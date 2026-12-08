#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/core/Prefs.h"

static int gChecks = 0;
static int gFail = 0;

static void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

static void Delete(const wchar_t* name) {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\PacketLens", 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        ::RegDeleteValueW(key, name);
        ::RegCloseKey(key);
    }
}

int main() {
    const wchar_t* kStr = L"selftest_str";
    const wchar_t* kInt = L"selftest_int";
    Delete(kStr);
    Delete(kInt);

    Check(pl::GetPrefStr(kStr).empty(), "missing string -> empty");
    Check(pl::GetPrefInt(kInt, -3) == -3, "missing int -> default");

    pl::SetPrefStr(kStr, L"中文,152,40");
    Check(pl::GetPrefStr(kStr) == L"中文,152,40", "string round trip with unicode/comma");
    pl::SetPrefStr(kStr, L"replaced");
    Check(pl::GetPrefStr(kStr) == L"replaced", "string overwrite");

    pl::SetPrefInt(kInt, -7);
    Check(pl::GetPrefInt(kInt, 0) == -7, "int round trip negative");
    pl::SetPrefInt(kInt, 120);
    Check(pl::GetPrefInt(kInt, 0) == 120, "int overwrite");

    Delete(kStr);
    Delete(kInt);
    Check(pl::GetPrefStr(L"selftest_absent_zz").empty(), "absent string stays empty");
    Check(pl::GetPrefInt(L"selftest_absent_zz", 9) == 9, "absent int stays default");

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
