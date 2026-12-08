#include <cstdio>
#include <vector>

#include "../src/core/Timeline.h"

static int gChecks = 0;
static int gFail = 0;

static void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

static pl::StoredFrame Tcp(uint64_t ts, const pl::IpAddr& src, uint16_t sp, const pl::IpAddr& dst, uint16_t dp,
                           uint8_t flags, uint32_t seq, uint32_t len) {
    pl::StoredFrame f;
    f.tsMicros = ts;
    f.src = src;
    f.dst = dst;
    f.srcPort = sp;
    f.dstPort = dp;
    f.proto = 6;
    f.tcpFlags = flags;
    f.tcpSeq = seq;
    f.len = len;
    return f;
}

int main() {
    const pl::IpAddr a = pl::IpAddr::V4(0x0A000001u);
    const pl::IpAddr b = pl::IpAddr::V4(0x0A000002u);
    const pl::IpAddr other = pl::IpAddr::V4(0x0A000009u);

    pl::SessionRow s;
    s.ipA = a;
    s.portA = 12345;
    s.ipB = b;
    s.portB = 80;
    s.proto = 6;

    std::vector<pl::StoredFrame> frames;
    frames.push_back(Tcp(1000, a, 12345, b, 80, 0x02, 100, 54));
    frames.push_back(Tcp(1500, b, 80, a, 12345, 0x12, 500, 54));
    frames.push_back(Tcp(2000, a, 12345, b, 80, 0x10, 101, 54));
    frames.push_back(Tcp(3000, a, 12345, b, 80, 0x18, 101, 100));
    frames.push_back(Tcp(4000, a, 12345, b, 80, 0x18, 101, 100));
    frames.push_back(Tcp(5000, other, 9999, b, 80, 0x02, 7, 54));
    frames.push_back(Tcp(6000, b, 80, a, 12345, 0x11, 501, 54));

    bool truncated = true;
    const std::vector<pl::TimelineEvent> ev = pl::BuildTimeline(frames, s, 400, &truncated);
    Check(ev.size() == 6, "unrelated session filtered out");
    Check(!truncated, "no truncation below cap");
    Check(ev[0].tcpFlags == 0x02 && !ev[0].reverse, "syn forward");
    Check(pl::FlagText(ev[0].tcpFlags) == L"S", "flag text syn");
    Check(ev[1].reverse, "syn-ack reversed");
    Check(pl::FlagText(ev[1].tcpFlags) == L"S·A", "flag text syn-ack");
    Check(ev[2].deltaMicros == 500, "delta from previous event");
    Check(ev[0].deltaMicros == 0, "first event has zero delta");
    Check(!ev[3].retx, "first data frame not retx");
    Check(ev[4].retx, "same seq payload flagged as retx");
    Check(!ev[5].retx, "reverse direction retx bookkeeping separate");
    Check(pl::FlagText(0) == L"-", "empty flags render dash");
    Check(pl::FlagText(0x14) == L"A·R", "rst+ack text");

    bool trunc2 = false;
    const std::vector<pl::TimelineEvent> shortList = pl::BuildTimeline(frames, s, 3, &trunc2);
    Check(shortList.size() == 3, "cap respected");
    Check(trunc2, "truncation reported");
    Check(shortList[2].tsMicros == 2000, "earliest frames kept");

    pl::SessionRow udp = s;
    udp.proto = 17;
    Check(pl::BuildTimeline(frames, udp).empty(), "proto mismatch yields empty timeline");

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
