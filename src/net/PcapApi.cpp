#include "PcapApi.h"
#include "../core/Util.h"

namespace pl {

bool PcapApi::load() {
    if (module_) return true;
    module_ = ::LoadLibraryW(L"wpcap.dll");
    if (!module_) {
        error_ = L"未找到 wpcap.dll（未安装 Npcap）";
        return false;
    }
    openLive_ = reinterpret_cast<FnOpenLive>(::GetProcAddress(module_, "pcap_open_live"));
    nextEx_ = reinterpret_cast<FnNextEx>(::GetProcAddress(module_, "pcap_next_ex"));
    datalink_ = reinterpret_cast<FnDatalink>(::GetProcAddress(module_, "pcap_datalink"));
    close_ = reinterpret_cast<FnClose>(::GetProcAddress(module_, "pcap_close"));
    getErr_ = reinterpret_cast<FnGetErr>(::GetProcAddress(module_, "pcap_geterr"));
    openDead_ = reinterpret_cast<FnOpenDead>(::GetProcAddress(module_, "pcap_open_dead"));
    compile_ = reinterpret_cast<FnCompile>(::GetProcAddress(module_, "pcap_compile"));
    setFilter_ = reinterpret_cast<FnSetFilter>(::GetProcAddress(module_, "pcap_setfilter"));
    freeCode_ = reinterpret_cast<FnFreeCode>(::GetProcAddress(module_, "pcap_freecode"));
    if (!openLive_ || !nextEx_ || !datalink_ || !close_ || !getErr_) {
        error_ = L"wpcap.dll 缺少必要的导出函数";
        ::FreeLibrary(module_);
        module_ = nullptr;
        return false;
    }
    error_.clear();
    return true;
}

void* PcapApi::openLive(const std::string& device, int snaplen, int timeoutMs, std::wstring& err) const {
    if (!openLive_) {
        err = L"wpcap.dll 尚未载入";
        return nullptr;
    }
    char errbuf[512] = {};
    void* handle = openLive_(device.c_str(), snaplen, 0, timeoutMs, errbuf);
    if (!handle) err = WidenAnsi(errbuf[0] ? errbuf : "pcap_open_live failed");
    return handle;
}

int PcapApi::nextEx(void* p, const PcapPkthdr** hdr, const unsigned char** data, std::wstring& err) const {
    if (!nextEx_ || !p) return -1;
    const int rc = nextEx_(p, const_cast<PcapPkthdr**>(hdr), data);
    if (rc == -1 && getErr_) err = WidenAnsi(getErr_(p));
    return rc;
}

int PcapApi::datalink(void* p) const { return datalink_ && p ? datalink_(p) : -1; }

void PcapApi::close(void* p) const {
    if (close_ && p) close_(p);
}

void* PcapApi::openDead(int linkType, int snaplen, std::wstring& err) const {
    if (!openDead_) {
        err = L"wpcap.dll 缺少 pcap_open_dead";
        return nullptr;
    }
    void* h = openDead_(linkType, snaplen);
    if (!h) err = L"pcap_open_dead 失败";
    return h;
}

bool PcapApi::compile(void* p, const std::string& expr, BpfProgram& prog, std::wstring& err) const {
    if (!compile_ || !p) {
        err = L"当前 Npcap 不支持表达式编译";
        return false;
    }
    prog = BpfProgram{};
    if (compile_(p, &prog, expr.c_str(), 1, 0xFFFFFF00u) != 0) {
        err = getErr_ ? WidenAnsi(getErr_(p)) : L"表达式编译失败";
        if (err.empty()) err = L"表达式编译失败";
        return false;
    }
    return true;
}

bool PcapApi::setFilter(void* p, const BpfProgram& prog, std::wstring& err) const {
    if (!setFilter_ || !p) {
        err = L"当前 Npcap 不支持内核过滤";
        return false;
    }
    BpfProgram copy = prog;
    if (setFilter_(p, &copy) != 0) {
        err = getErr_ ? WidenAnsi(getErr_(p)) : L"设置过滤器失败";
        return false;
    }
    return true;
}

void PcapApi::freeCode(BpfProgram& prog) const {
    if (freeCode_ && prog.bf_insns) freeCode_(&prog);
    prog = BpfProgram{};
}

}  // namespace pl
