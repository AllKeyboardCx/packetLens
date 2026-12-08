#pragma once
#include <windows.h>
#include <string>

namespace pl {

// Mirrors the Windows layout of libpcap's pcap_pkthdr.
struct PcapPkthdr {
    long tv_sec;
    long tv_usec;
    unsigned int caplen;
    unsigned int len;
};

struct BpfProgram {
    unsigned int bf_len = 0;
    void* bf_insns = nullptr;
};

class PcapApi {
public:
    bool load();
    bool available() const { return module_ != nullptr; }
    const std::wstring& error() const { return error_; }

    void* openLive(const std::string& device, int snaplen, int timeoutMs, std::wstring& err) const;
    int nextEx(void* p, const PcapPkthdr** hdr, const unsigned char** data, std::wstring& err) const;
    int datalink(void* p) const;
    void* openDead(int linkType, int snaplen, std::wstring& err) const;
    bool compile(void* p, const std::string& expr, BpfProgram& prog, std::wstring& err) const;
    bool setFilter(void* p, const BpfProgram& prog, std::wstring& err) const;
    void freeCode(BpfProgram& prog) const;
    void close(void* p) const;

private:
    HMODULE module_ = nullptr;
    std::wstring error_;

    typedef void* (*FnOpenLive)(const char*, int, int, int, char*);
    typedef int (*FnNextEx)(void*, PcapPkthdr**, const unsigned char**);
    typedef int (*FnDatalink)(void*);
    typedef void (*FnClose)(void*);
    typedef const char* (*FnGetErr)(void*);
    typedef void* (*FnOpenDead)(int, int);
    typedef int (*FnCompile)(void*, BpfProgram*, const char*, int, unsigned int);
    typedef int (*FnSetFilter)(void*, BpfProgram*);
    typedef void (*FnFreeCode)(BpfProgram*);

    FnOpenLive openLive_ = nullptr;
    FnNextEx nextEx_ = nullptr;
    FnDatalink datalink_ = nullptr;
    FnClose close_ = nullptr;
    FnGetErr getErr_ = nullptr;
    FnOpenDead openDead_ = nullptr;
    FnCompile compile_ = nullptr;
    FnSetFilter setFilter_ = nullptr;
    FnFreeCode freeCode_ = nullptr;
};

}  // namespace pl
