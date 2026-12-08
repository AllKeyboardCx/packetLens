#pragma once
#include <windows.h>
#include "Theme.h"

namespace pl::ui {

constexpr UINT kMsgThemeChange = WM_APP + 7;

// Keeps the DWM title bar in sync with the current palette.
inline void ApplyDwmTitleBar(HWND hwnd) {
    if (!hwnd) return;
    HMODULE dwm = ::LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using PfnSetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto setAttr = reinterpret_cast<PfnSetAttr>(::GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (setAttr) {
        BOOL dark = theme::isLight() ? FALSE : TRUE;
        setAttr(hwnd, 20, &dark, sizeof(dark));  // DWMWA_USE_IMMERSIVE_DARK_MODE
        setAttr(hwnd, 19, &dark, sizeof(dark));  // pre-20H1 fallback
    }
    ::FreeLibrary(dwm);
}

}  // namespace pl::ui
