// Checks the Npcap BPF plumbing (skipped when Npcap is not installed).
#include "../src/net/PcapApi.h"

#include <cstdio>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

}  // namespace

int main() {
    pl::PcapApi api;
    if (!api.load()) {
        std::printf("SKIP: Npcap not available (%ls)\n", api.error().c_str());
        std::printf("0 checks, 0 failures\n");
        return 0;
    }
    std::wstring err;
    void* dead = api.openDead(1, 65536, err);
    Check(dead != nullptr, "pcap_open_dead");
    if (!dead) {
        std::printf("%d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }

    pl::BpfProgram prog{};
    Check(api.compile(dead, "tcp port 443", prog, err), "compile tcp port 443");
    Check(prog.bf_len > 0 && prog.bf_insns != nullptr, "compiled program has instructions");
    api.freeCode(prog);
    Check(prog.bf_insns == nullptr && prog.bf_len == 0, "freecode clears program");

    pl::BpfProgram vlan{};
    Check(api.compile(dead, "vlan and ip6", vlan, err), "compile vlan and ip6");
    api.freeCode(vlan);

    pl::BpfProgram bad{};
    const bool okBad = api.compile(dead, "tcp port 99999 and", bad, err);
    Check(!okBad, "invalid expression rejected");
    Check(!err.empty(), "invalid expression has error text");
    api.freeCode(bad);

    api.close(dead);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
