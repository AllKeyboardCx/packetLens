#include "Timeline.h"

#include <algorithm>

namespace pl {

namespace {

bool SameEndpoint(const StoredFrame& f, const IpAddr& ip, uint16_t port) {
    return f.src == ip && f.srcPort == port;
}

}  // namespace

std::wstring FlagText(uint8_t flags) {
    std::wstring out;
    struct Bit {
        uint8_t mask;
        const wchar_t* text;
    };
    static const Bit kBits[] = {{0x02, L"S"}, {0x10, L"A"}, {0x08, L"P"}, {0x01, L"F"}, {0x04, L"R"},
                                {0x20, L"U"}, {0x40, L"E"}, {0x80, L"C"}};
    for (const Bit& b : kBits) {
        if ((flags & b.mask) == 0) continue;
        if (!out.empty()) out += L"·";
        out += b.text;
    }
    return out.empty() ? std::wstring(L"-") : out;
}

std::vector<TimelineEvent> BuildTimeline(const std::vector<StoredFrame>& frames, const SessionRow& session,
                                         size_t maxEvents, bool* truncated) {
    std::vector<TimelineEvent> out;
    if (truncated) *truncated = false;
    size_t total = 0;
    uint32_t lastPayloadSeq[2] = {0, 0};
    uint64_t prevTs = 0;
    bool havePrev = false;
    for (const StoredFrame& f : frames) {
        if (f.proto != session.proto) continue;
        const bool forward = SameEndpoint(f, session.ipA, session.portA) && f.dst == session.ipB &&
                             f.dstPort == session.portB;
        const bool backward = SameEndpoint(f, session.ipB, session.portB) && f.dst == session.ipA &&
                              f.dstPort == session.portA;
        if (!forward && !backward) continue;
        ++total;
        if (out.size() >= maxEvents) {
            if (truncated) *truncated = true;
            continue;
        }
        const int dir = forward ? 0 : 1;
        TimelineEvent ev;
        ev.tsMicros = f.tsMicros;
        ev.reverse = backward;
        ev.proto = f.proto;
        ev.tcpFlags = f.tcpFlags;
        ev.len = f.len;
        if (havePrev && f.tsMicros >= prevTs) {
            ev.deltaMicros = static_cast<uint32_t>(f.tsMicros - prevTs);
        }
        if (f.proto == 6) {
            const bool hasPayload = f.len > 54;
            if (hasPayload && f.tcpSeq != 0 && f.tcpSeq == lastPayloadSeq[dir]) ev.retx = true;
            if (hasPayload) lastPayloadSeq[dir] = f.tcpSeq;
        }
        prevTs = f.tsMicros;
        havePrev = true;
        out.push_back(ev);
    }
    if (truncated && total > maxEvents) *truncated = true;
    return out;
}

}  // namespace pl
