#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "../core/FrameStore.h"
#include "SessionTable.h"

namespace pl {

struct TimelineEvent {
    uint64_t tsMicros = 0;
    uint32_t deltaMicros = 0;
    bool reverse = false;
    uint8_t proto = 0;
    uint8_t tcpFlags = 0;
    uint32_t len = 0;
    bool retx = false;
};

// Frames of one bidirectional session, oldest first, capped at maxEvents.
std::vector<TimelineEvent> BuildTimeline(const std::vector<StoredFrame>& frames, const SessionRow& session,
                                         size_t maxEvents = 400, bool* truncated = nullptr);

// "S·A" / "F" / "R" / "-"
std::wstring FlagText(uint8_t flags);

}  // namespace pl
