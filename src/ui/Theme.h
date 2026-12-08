#pragma once
#include <cstdint>

namespace pl::theme {

// Runtime palette: values are plain variables so the whole UI can switch
// between dark and light without restarting.
inline bool lightMode = false;

inline uint32_t kBgTop      = 0x0A0D12;
inline uint32_t kBgBottom   = 0x0E1319;
inline uint32_t kCard       = 0x151A21;
inline uint32_t kCardTop    = 0x181E26;
inline uint32_t kCardHover  = 0x1A2129;
inline uint32_t kBorder     = 0x232B36;
inline uint32_t kBorderSoft = 0x1C232D;

inline uint32_t kText       = 0xE6EDF3;
inline uint32_t kTextDim    = 0x9AA6B2;
inline uint32_t kTextFaint  = 0x6B7787;

inline uint32_t kUp         = 0xFFA24B;
inline uint32_t kUpDim      = 0x7A4B22;
inline uint32_t kDown       = 0x4CC9F0;
inline uint32_t kDownDim    = 0x1E5A6E;
inline uint32_t kOk         = 0x3DDC97;
inline uint32_t kWarn       = 0xFF6B6B;
inline uint32_t kAccent     = 0x7C8CFF;

inline void applyDark() {
    lightMode = false;
    kBgTop = 0x0A0D12; kBgBottom = 0x0E1319;
    kCard = 0x151A21; kCardTop = 0x181E26; kCardHover = 0x1A2129;
    kBorder = 0x232B36; kBorderSoft = 0x1C232D;
    kText = 0xE6EDF3; kTextDim = 0x9AA6B2; kTextFaint = 0x6B7787;
    kUp = 0xFFA24B; kUpDim = 0x7A4B22; kDown = 0x4CC9F0; kDownDim = 0x1E5A6E;
    kOk = 0x3DDC97; kWarn = 0xFF6B6B; kAccent = 0x7C8CFF;
}

inline void applyLight() {
    lightMode = true;
    kBgTop = 0xF7F9FC; kBgBottom = 0xEEF2F8;
    kCard = 0xFFFFFF; kCardTop = 0xFBFCFE; kCardHover = 0xEEF3FA;
    kBorder = 0xD6DDE8; kBorderSoft = 0xE6ECF4;
    kText = 0x1B2430; kTextDim = 0x55616F; kTextFaint = 0x8894A3;
    kUp = 0xD97706; kUpDim = 0xF5D9B8; kDown = 0x0E7CA8; kDownDim = 0xB9E2F0;
    kOk = 0x14865F; kWarn = 0xC8383F; kAccent = 0x4F5FD6;
}

inline bool isLight() { return lightMode; }

// Metrics (DIPs)
constexpr float kPad        = 22.f;
constexpr float kGap        = 14.f;
constexpr float kRadius     = 14.f;
constexpr float kRadiusSm   = 10.f;

}  // namespace pl::theme
