#include "App.h"
#include "../core/CsvExport.h"
#include "../core/Format.h"
#include "../core/Log.h"
#include "../core/Util.h"
#include "../net/FrameParser.h"
#include "../net/PcapFile.h"
#include <iphlpapi.h>
#include <algorithm>
#include <cstdio>

namespace pl {
namespace {

bool LooksVirtual(const std::wstring& name) {
    static const wchar_t* kVirtual[] = {L"VMware", L"VirtualBox", L"Loopback", L"Hyper-V", L"vEthernet",
                                        L"TAP-", L"WAN Miniport", L"Bluetooth", L"Pseudo", L"Teredo"};
    for (const wchar_t* key : kVirtual) {
        if (name.find(key) != std::wstring::npos) return true;
    }
    return false;
}

uint32_t DefaultRouteIfIndex() {
    DWORD best = 0;
    const uint32_t probe = 0x08080808u;  // 8.8.8.8 as network-order bytes
    if (::GetBestInterface(probe, &best) == NO_ERROR) return static_cast<uint32_t>(best);
    return 0;
}

std::wstring NowTimeString() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t buf[16];
    std::swprintf(buf, 16, L"%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buf;
}

}  // namespace

bool App::initialize() {
    elevated_ = IsProcessElevated();
    pcap_.load();  // failure is fine: counter mode will be used
    adapters_ = EnumerateAdapters();

    selected_ = -1;
    const uint32_t bestIf = DefaultRouteIfIndex();
    if (bestIf) {
        for (size_t i = 0; i < adapters_.size(); ++i) {
            const Adapter& ad = adapters_[i];
            if (ad.ifIndex == bestIf && ad.up && !ad.ipv4.empty()) {
                selected_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (selected_ < 0) {
        for (size_t i = 0; i < adapters_.size(); ++i) {
            const Adapter& ad = adapters_[i];
            if (ad.up && !ad.ipv4.empty() && !ad.loopback && !LooksVirtual(ad.name + L" " + ad.description)) {
                selected_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (selected_ < 0) {
        for (size_t i = 0; i < adapters_.size(); ++i) {
            const Adapter& ad = adapters_[i];
            if (ad.up && !ad.ipv4.empty() && !ad.loopback) {
                selected_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (selected_ < 0 && !adapters_.empty()) selected_ = 0;

    std::wstring summary = L"init: adapters=" + std::to_wstring(adapters_.size()) +
                           L" npcap=" + (pcap_.available() ? L"yes" : L"no") +
                           L" elevated=" + (elevated_ ? L"yes" : L"no");
    if (const Adapter* ad = currentAdapter()) summary += L" selected=" + ad->name + L" device=" + WidenUtf8(ad->device);
    LogLine(summary);
    return true;
}

void App::select(int index) {
    if (index < 0 || index >= static_cast<int>(adapters_.size())) return;
    std::lock_guard<std::mutex> lock(mu_);
    if (state_ != CaptureState::Idle) return;
    selected_ = index;
}

CaptureState App::state() const {
    std::lock_guard<std::mutex> lock(mu_);
    return state_;
}

CaptureMode App::mode() const {
    std::lock_guard<std::mutex> lock(mu_);
    return mode_;
}

std::wstring App::lastError() const {
    std::lock_guard<std::mutex> lock(mu_);
    return lastError_;
}

const Adapter* App::currentAdapter() const {
    if (selected_ < 0 || selected_ >= static_cast<int>(adapters_.size())) return nullptr;
    return &adapters_[static_cast<size_t>(selected_)];
}

bool App::start() {
    releaseFile();
    std::lock_guard<std::mutex> lock(mu_);
    if (state_ != CaptureState::Idle) return false;
    if (worker_.joinable()) {
        // previous worker already finished
        worker_.join();
    }

    model_.reset();
    frames_.clear();
    payloads_.clear();
    sessions_.reset();
    {
        std::lock_guard<std::mutex> lock(appMu_);
        appStats_.clear();
    }
    lastError_.clear();
    stop_.store(false);

    const Adapter* ad = currentAdapter();
    if (!ad) {
        lastError_ = L"没有可用的网卡";
        return false;
    }

    if (pcap_.available()) {
        std::wstring err;
        void* handle = pcap_.openLive(ad->device, 65536, 100, err);
        if (handle) {
            const int link = pcap_.datalink(handle);
            if (link != 1) {
                pcap_.close(handle);
                lastError_ = L"该链路类型不是以太网，暂不支持";
            } else {
                std::wstring bexpr;
                {
                    std::lock_guard<std::mutex> bl(bpfMu_);
                    bexpr = bpf_;
                }
                if (!bexpr.empty()) {
                    BpfProgram prog{};
                    std::wstring berr;
                    bool ok = pcap_.compile(handle, NarrowUtf8(bexpr), prog, berr);
                    if (ok) ok = pcap_.setFilter(handle, prog, berr);
                    pcap_.freeCode(prog);
                    if (!ok) {
                        pcap_.close(handle);
                        lastError_ = L"过滤器无效：" + berr;
                        LogLine(L"bpf: rejected " + bexpr + L" -> " + berr);
                        return false;
                    }
                    LogLine(L"bpf: applied \"" + bexpr + L"\"");
                }
                mode_ = CaptureMode::Pcap;
                state_ = CaptureState::Capturing;
                std::vector<uint32_t> ips = ad->ipv4;
                worker_ = std::thread(&App::pcapLoop, this, handle, ips);
                LogLine(L"start: mode=pcap adapter=" + ad->name);
                return true;
            }
        } else {
            LogLine(L"pcap_open_live failed: " + err);
            lastError_ = elevated_ ? (err.empty() ? L"打开网卡失败" : err) : L"普通权限无法打开网卡（需管理员权限）";
        }
    } else {
        lastError_ = pcap_.error();
    }

    // graceful degradation: system interface counters (no per-packet data, no sessions)
    sessions_.reset();
    std::wstring cerr;
    if (counter_.open(ad->ifIndex, cerr)) {
        mode_ = CaptureMode::Counter;
        state_ = CaptureState::Capturing;
        worker_ = std::thread(&App::counterLoop, this);
        LogLine(L"start: mode=counter adapter=" + ad->name + L" (pcap unavailable: " + lastError_ + L")");
        return true;
    }
    if (!cerr.empty()) lastError_ += (lastError_.empty() ? L"" : L"；") + cerr;
    state_ = CaptureState::Idle;
    mode_ = CaptureMode::None;
    return false;
}

void App::stop() {
    stop_.store(true);
    if (worker_.joinable()) worker_.join();
    counter_.close();
    LogLine(L"stop");
    std::lock_guard<std::mutex> lock(mu_);
    state_ = CaptureState::Idle;
    mode_ = CaptureMode::None;
}

void App::shutdown() { stop(); }

void App::tick(double dtSeconds) {
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (mode_ == CaptureMode::File) {
            std::lock_guard<std::mutex> rlock(replayMu_);
            if (replayReady_ && replayPlaying_ && !replay_.empty()) {
                replayClockUs_ += static_cast<uint64_t>(dtSeconds * 1000000.0 * replaySpeed_);
                while (replayPos_ < replay_.size() &&
                       replay_[replayPos_].stored.tsMicros <= replayClockUs_) {
                    feedReplayLocked(replayPos_);
                    ++replayPos_;
                }
                if (replayPos_ >= replay_.size()) {
                    replayPlaying_ = false;
                    replayClockUs_ = replayLastUs_;
                }
            }
            return;
        }
    }
    model_.tick(dtSeconds);
    statsClock_ += dtSeconds;
    if (statsClock_ >= 10.0) {
        statsClock_ = 0.0;
        const Snapshot s = model_.snapshot();
        wchar_t buf[160];
        std::swprintf(buf, 160, L"stats: up=%.0f B/s down=%.0f B/s frames=%llu proto=%llu/%llu/%llu", s.upRate,
                      s.downRate, static_cast<unsigned long long>(s.frames),
                      static_cast<unsigned long long>(s.protoFrames[0]),
                      static_cast<unsigned long long>(s.protoFrames[1]),
                      static_cast<unsigned long long>(s.protoFrames[2]));
        LogLine(buf);
    }
}

bool App::relaunchElevated() { return RelaunchElevated(L""); }

void App::failCapture(const std::wstring& why) {
    LogLine(L"capture failed: " + why);
    std::lock_guard<std::mutex> lock(mu_);
    lastError_ = why;
    state_ = CaptureState::Idle;
    mode_ = CaptureMode::None;
}

void App::pcapLoop(void* handle, std::vector<uint32_t> localIps) {
    while (!stop_.load()) {
        const PcapPkthdr* hdr = nullptr;
        const unsigned char* data = nullptr;
        std::wstring err;
        const int rc = pcap_.nextEx(handle, &hdr, &data, err);
        if (rc == 1) {
            if (!hdr || !data) continue;
            const uint64_t tsUs = static_cast<uint64_t>(hdr->tv_sec) * 1000000ull +
                                  static_cast<uint64_t>(hdr->tv_usec < 0 ? 0 : hdr->tv_usec);
            const FrameInfo info = ParseEthernetFrame(data, hdr->caplen, hdr->len, tsUs);
            if (!info.valid) {
                model_.addOtherFrame();
                continue;
            }

            const int64_t nowMs = static_cast<int64_t>(::GetTickCount64());
            if (procRefreshMs_ == 0 || nowMs - procRefreshMs_ >= 400) {
                procRefreshMs_ = nowMs;
                std::lock_guard<std::mutex> lock(procMu_);
                procmap_.refresh();
                procmap_.resolvePids();
                if (++procLogTick_ % 20 == 0) {
                    LogLine(L"procmap: tcp=" + std::to_wstring(procmap_.tcpRows()) + L" udp=" +
                            std::to_wstring(procmap_.udpRows()) + L" conns=" +
                            std::to_wstring(procmap_.connections()) + L" names=" +
                            std::to_wstring(procmap_.names()));
                }
            }
            uint32_t pid = 0;
            {
                std::lock_guard<std::mutex> lock(procMu_);
                if (!info.src.v6 && !procmap_.pidFor(info.proto, info.src.v4(), info.srcPort, pid)) {
                    if (!info.dst.v6) procmap_.pidFor(info.proto, info.dst.v4(), info.dstPort, pid);
                }
            }
            const uint32_t wantPid = appFilter_.load();
            if (wantPid != 0 && pid != wantPid) continue;
            const bool localSrc =
                !info.src.v6 && std::find(localIps.begin(), localIps.end(), info.src.v4()) != localIps.end();
            const bool localDst =
                !info.dst.v6 && std::find(localIps.begin(), localIps.end(), info.dst.v4()) != localIps.end();

            bool outbound = false;
            if (localSrc) {
                outbound = true;
            } else if (localDst) {
                outbound = false;
            } else {
                model_.addProtocol(info.proto, info.origLen);  // not addressed to us
                continue;
            }
            if (outbound) {
                model_.addOutbound(info.origLen);
            } else {
                model_.addInbound(info.origLen);
            }
            model_.addProtocol(info.proto, info.origLen);

            FrameRow row;
            row.time = NowTimeString();
            row.outbound = outbound;
            row.src = IpTextAscii(info.src);
            row.dst = IpTextAscii(info.dst);
            row.sport = info.srcPort;
            row.dport = info.dstPort;
            row.proto = info.proto;
            row.len = info.origLen;
            model_.pushFrame(row);

            StoredFrame stored;
            stored.tsMicros = info.tsMicros;
            stored.src = info.src;
            stored.dst = info.dst;
            stored.vlan = info.vlan;
            stored.vlanId = info.vlanId;
            stored.srcPort = info.srcPort;
            stored.dstPort = info.dstPort;
            stored.proto = info.proto;
            stored.tcpFlags = info.tcpFlags;
            stored.tcpSeq = info.tcpSeq;
            stored.outbound = outbound ? 1 : 0;
            stored.len = info.origLen;
            stored.pid = pid;
            const uint64_t seq = frames_.push(stored);
            payloads_.put(seq, data, static_cast<uint32_t>(hdr->caplen), info.origLen);
            std::wstring appName;
            {
                std::lock_guard<std::mutex> lock(appMu_);
                AppInfo& stat = appStats_[pid];
                stat.pid = pid;
                ++stat.packets;
                stat.bytes += info.origLen;
                appName = stat.name;
            }
            if (appName.empty() && pid != 0) {
                std::lock_guard<std::mutex> lock(procMu_);
                appName = procmap_.nameOf(pid);
            }
            sessions_.add(info.src, info.srcPort, info.dst, info.dstPort, info.proto, info.origLen,
                          info.tsMicros, pid, appName);
        } else if (rc == 0) {
            continue;  // read timeout
        } else {
            if (!stop_.load()) failCapture(err.empty() ? L"抓包中断" : err);
            break;
        }
    }
    pcap_.close(handle);
}

void App::counterLoop() {
    uint64_t lastIn = 0;
    uint64_t lastOut = 0;
    bool first = true;
    while (!stop_.load()) {
        uint64_t in = 0;
        uint64_t out = 0;
        std::wstring err;
        if (!counter_.sample(in, out, err)) {
            if (!stop_.load()) failCapture(err);
            break;
        }
        if (first) {
            first = false;
        } else {
            if (in > lastIn) model_.addInbound(static_cast<uint32_t>(std::min<uint64_t>(in - lastIn, 0xFFFFFFFFull)));
            if (out > lastOut) model_.addOutbound(static_cast<uint32_t>(std::min<uint64_t>(out - lastOut, 0xFFFFFFFFull)));
        }
        lastIn = in;
        lastOut = out;
        for (int i = 0; i < 5 && !stop_.load(); ++i) ::Sleep(100);
    }
}



bool App::fileMode() const {
    std::lock_guard<std::mutex> lock(mu_);
    return mode_ == CaptureMode::File;
}

bool App::fileLoading() const {
    std::lock_guard<std::mutex> lock(mu_);
    return fileLoading_;
}

float App::fileProgress() const {
    const uint64_t total = fileTotal_.load();
    if (total == 0) return 0.f;
    const double ratio = static_cast<double>(fileParsed_.load()) / static_cast<double>(total);
    if (ratio <= 0.0) return 0.f;
    if (ratio >= 1.0) return 1.f;
    return static_cast<float>(ratio);
}

std::wstring App::fileError() const {
    std::lock_guard<std::mutex> lock(mu_);
    return fileError_;
}

FileSummary App::fileSummary() const {
    std::lock_guard<std::mutex> lock(mu_);
    return summary_;
}


void App::setAppFilter(uint32_t pid) {
    if (appFilter_.load() == pid) return;
    appFilter_.store(pid);
    // Views should only ever show frames that belong to the current filter.
    frames_.clear();
    payloads_.clear();
    sessions_.reset();
    if (pid == 0) {
        LogLine(L"app: filter -> all");
        return;
    }
    std::wstring name;
    {
        std::lock_guard<std::mutex> lock(procMu_);
        name = procmap_.nameOf(pid);
    }
    LogLine(L"app: filter -> " + (name.empty() ? std::wstring(L"pid") : name) + L" (pid=" +
            std::to_wstring(pid) + L")");
}

std::wstring App::bpf() const {
    std::lock_guard<std::mutex> lock(bpfMu_);
    return bpf_;
}

bool App::validateBpf(const std::wstring& expr, std::wstring& err) const {
    if (expr.empty()) return true;
    if (!pcap_.available()) {
        err = L"未安装 Npcap，无法使用内核过滤";
        return false;
    }
    void* dead = pcap_.openDead(1, 65536, err);
    if (!dead) return false;
    BpfProgram prog{};
    const bool ok = pcap_.compile(dead, NarrowUtf8(expr), prog, err);
    pcap_.freeCode(prog);
    pcap_.close(dead);
    return ok;
}

void App::setBpf(const std::wstring& expr) {
    {
        std::lock_guard<std::mutex> lock(bpfMu_);
        bpf_ = expr;
    }
    LogLine(expr.empty() ? L"bpf: cleared" : L"bpf: set \"" + expr + L"\"");
    if (state() == CaptureState::Capturing) {
        stop();
        start();
    }
}

std::wstring App::appNameOf(uint32_t pid) const {
    if (pid == 0) return L"未归属进程";
    {
        std::lock_guard<std::mutex> lock(appMu_);
        auto it = appStats_.find(pid);
        if (it != appStats_.end() && !it->second.name.empty()) return it->second.name;
    }
    {
        std::lock_guard<std::mutex> lock(procMu_);
        const std::wstring name = procmap_.nameOf(pid);
        if (!name.empty()) return name;
    }
    return L"pid " + std::to_wstring(pid);
}

std::vector<AppInfo> App::appList() const {
    std::vector<AppInfo> out;
    {
        std::lock_guard<std::mutex> lock(appMu_);
        out.reserve(appStats_.size());
        for (const auto& kv : appStats_) out.push_back(kv.second);
    }
    {
        std::lock_guard<std::mutex> lock(procMu_);
        for (AppInfo& info : out) info.name = procmap_.nameOf(info.pid);
    }
    std::sort(out.begin(), out.end(), [](const AppInfo& a, const AppInfo& b) {
        if (a.bytes != b.bytes) return a.bytes > b.bytes;
        return a.packets > b.packets;
    });
    return out;
}

// ---------------------------------------------------------------- offline files

void App::releaseFile() {
    fileStop_.store(true);
    if (fileWorker_.joinable()) fileWorker_.join();
    std::lock_guard<std::mutex> lock(mu_);
    summary_ = FileSummary{};
    fileLoading_ = false;
    fileError_.clear();
    fileParsed_.store(0);
    fileTotal_.store(0);
    if (state_ == CaptureState::Idle) mode_ = CaptureMode::None;
}

bool App::loadFile(const std::wstring& path) {
    if (state_ != CaptureState::Idle) stop();
    releaseFile();

    PcapFileReader probe;
    PcapFileInfo info{};
    std::wstring err;
    if (!probe.open(path, info, err)) {
        {
            std::lock_guard<std::mutex> lock(mu_);
            lastError_ = err;
        }
        LogLine(L"file: open failed " + err);
        return false;
    }
    const uint64_t total = probe.fileSize();
    probe.close();

    model_.reset();
    frames_.clear();
    sessions_.reset();

    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring name = (slash == std::wstring::npos) ? path : path.substr(slash + 1);

    {
        std::lock_guard<std::mutex> lock(mu_);
        summary_ = FileSummary{};
        summary_.name = name;
        fileLoading_ = true;
        fileError_.clear();
        lastError_.clear();
        mode_ = CaptureMode::File;
    }
    fileParsed_.store(0);
    fileTotal_.store(total);
    fileStop_.store(false);
    fileWorker_ = std::thread(&App::fileLoop, this, path, total);
    LogLine(L"file: loading " + name + L" (" + std::to_wstring(total) + L" bytes)");
    return true;
}

void App::closeFile() {
    const bool wasFile = fileMode();
    releaseFile();
    if (!wasFile) return;
    model_.reset();
    frames_.clear();
    sessions_.reset();
    LogLine(L"file: closed");
}

void App::fileLoop(std::wstring path, uint64_t totalBytes) {
    (void)totalBytes;
    constexpr size_t kReplayCap = 400000;
    std::vector<ReplayFrame> local;
    PcapFileReader reader;
    PcapFileInfo info{};
    std::wstring err;
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t tcp = 0;
    uint64_t udp = 0;
    uint64_t other = 0;
    uint64_t firstTs = 0;
    uint64_t lastTs = 0;

    if (!reader.open(path, info, err)) {
        std::lock_guard<std::mutex> lock(mu_);
        fileLoading_ = false;
        fileError_ = err;
        lastError_ = err;
        LogLine(L"file: failed " + err);
        return;
    }

    model_.reset();
    frames_.clear();
    payloads_.clear();
    sessions_.reset();
    {
        std::lock_guard<std::mutex> lock(replayMu_);
        replay_.clear();
        replayReady_ = false;
        replayPlaying_ = false;
        replayPos_ = 0;
    }

    for (;;) {
        if (fileStop_.load()) break;
        const uint8_t* data = nullptr;
        uint32_t caplen = 0;
        uint32_t origLen = 0;
        uint64_t ts = 0;
        const int rc = reader.next(&data, &caplen, &origLen, &ts, err);
        if (rc == 0) break;
        if (rc < 0) {
            std::lock_guard<std::mutex> lock(mu_);
            fileLoading_ = false;
            fileError_ = err;
            LogLine(L"file: parse error " + err);
            return;
        }
        fileParsed_.store(reader.bytesRead());
        const FrameInfo fi = ParseEthernetFrame(data, caplen, origLen, ts);
        if (!fi.valid) {
            ++other;
            continue;
        }
        ++packets;
        bytes += fi.origLen;
        if (fi.proto == 6) {
            ++tcp;
        } else if (fi.proto == 17) {
            ++udp;
        } else {
            ++other;
        }
        if (firstTs == 0 || fi.tsMicros < firstTs) firstTs = fi.tsMicros;
        if (fi.tsMicros > lastTs) lastTs = fi.tsMicros;

        if (local.size() >= kReplayCap) continue;

        StoredFrame stored;
        stored.tsMicros = fi.tsMicros;
        stored.src = fi.src;
        stored.dst = fi.dst;
        stored.vlan = fi.vlan;
        stored.vlanId = fi.vlanId;
        stored.srcPort = fi.srcPort;
        stored.dstPort = fi.dstPort;
        stored.proto = fi.proto;
        stored.tcpFlags = fi.tcpFlags;
        stored.tcpSeq = fi.tcpSeq;
        stored.outbound = 0;
        stored.len = fi.origLen;
        ReplayFrame rf;
        rf.stored = stored;
        rf.bytes.assign(data, data + caplen);
        local.push_back(std::move(rf));

        if ((packets & 0x3FF) == 0) {
            std::lock_guard<std::mutex> lock(mu_);
            summary_.packets = packets;
            summary_.bytes = bytes;
        }
    }

    {
        std::lock_guard<std::mutex> lock(mu_);
        summary_.packets = packets;
        summary_.bytes = bytes;
        summary_.tcp = tcp;
        summary_.udp = udp;
        summary_.other = other;
        summary_.firstTs = firstTs;
        summary_.lastTs = lastTs;
        fileLoading_ = false;
    }
    {
        std::lock_guard<std::mutex> lock(replayMu_);
        replay_ = std::move(local);
        replayFirstUs_ = firstTs;
        replayLastUs_ = lastTs;
        replayClockUs_ = firstTs;
        replayPos_ = 0;
        replayReady_ = !replay_.empty();
        replayPlaying_ = replayReady_;
    }
    const double span = (lastTs > firstTs) ? static_cast<double>(lastTs - firstTs) / 1e6 : 0.0;
    wchar_t buf[256];
    std::swprintf(buf, 256, L"file: packets=%llu bytes=%llu tcp=%llu udp=%llu other=%llu span=%.3fs sessions=%llu",
                  static_cast<unsigned long long>(packets), static_cast<unsigned long long>(bytes),
                  static_cast<unsigned long long>(tcp), static_cast<unsigned long long>(udp),
                  static_cast<unsigned long long>(other), span,
                  static_cast<unsigned long long>(sessions_.seen()));
    LogLine(buf);
}

void App::feedReplayLocked(size_t index) {
    if (index >= replay_.size()) return;
    const ReplayFrame& rf = replay_[index];
    model_.addInbound(rf.stored.len);
    model_.addProtocol(rf.stored.proto, rf.stored.len);
    FrameRow row;
    row.time = FrameTimeText(rf.stored.tsMicros);
    row.outbound = false;
    row.src = IpTextAscii(rf.stored.src);
    row.dst = IpTextAscii(rf.stored.dst);
    row.sport = rf.stored.srcPort;
    row.dport = rf.stored.dstPort;
    row.proto = rf.stored.proto;
    row.len = rf.stored.len;
    model_.pushFrame(row);
    const uint64_t seq = frames_.push(rf.stored);
    payloads_.put(seq, rf.bytes.data(), static_cast<uint32_t>(rf.bytes.size()), rf.stored.len);
    sessions_.add(rf.stored.src, rf.stored.srcPort, rf.stored.dst, rf.stored.dstPort, rf.stored.proto,
                  rf.stored.len, rf.stored.tsMicros, 0, std::wstring());
}

bool App::replayReady() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replayReady_;
}

bool App::replayPlaying() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replayPlaying_;
}

float App::replaySpeed() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replaySpeed_;
}

double App::replayProgress() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    if (!replayReady_ || replayLastUs_ <= replayFirstUs_) return replayReady_ ? 1.0 : 0.0;
    if (replayClockUs_ <= replayFirstUs_) return 0.0;
    const double p = static_cast<double>(replayClockUs_ - replayFirstUs_) /
                     static_cast<double>(replayLastUs_ - replayFirstUs_);
    return p > 1.0 ? 1.0 : p;
}

double App::replayElapsed() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replayClockUs_ > replayFirstUs_ ? static_cast<double>(replayClockUs_ - replayFirstUs_) / 1e6 : 0.0;
}

double App::replayDuration() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replayLastUs_ > replayFirstUs_ ? static_cast<double>(replayLastUs_ - replayFirstUs_) / 1e6 : 0.0;
}

size_t App::replayCount() const {
    std::lock_guard<std::mutex> lock(replayMu_);
    return replay_.size();
}

void App::setReplayPlaying(bool on) {
    std::lock_guard<std::mutex> lock(replayMu_);
    if (!replayReady_) return;
    if (on && replayPos_ >= replay_.size()) {
        model_.reset();
        frames_.clear();
        payloads_.clear();
        sessions_.reset();
        replayPos_ = 0;
        replayClockUs_ = replayFirstUs_;
    }
    replayPlaying_ = on;
}

void App::setReplaySpeed(float speed) {
    std::lock_guard<std::mutex> lock(replayMu_);
    if (speed < 0.25f) speed = 0.25f;
    if (speed > 8.f) speed = 8.f;
    replaySpeed_ = speed;
}

void App::seekReplay(double frac) {
    std::lock_guard<std::mutex> lock(replayMu_);
    if (!replayReady_ || replay_.empty()) return;
    model_.reset();
    frames_.clear();
    payloads_.clear();
    sessions_.reset();
    replayPos_ = 0;
    const double clamped = frac < 0.0 ? 0.0 : (frac > 1.0 ? 1.0 : frac);
    const double span = static_cast<double>(replayLastUs_ - replayFirstUs_);
    const double target = static_cast<double>(replayFirstUs_) + span * clamped;
    while (replayPos_ < replay_.size() &&
           static_cast<double>(replay_[replayPos_].stored.tsMicros) <= target) {
        feedReplayLocked(replayPos_);
        ++replayPos_;
    }
    replayClockUs_ = static_cast<uint64_t>(target);
    replayPlaying_ = replayPos_ < replay_.size();
}

}  // namespace pl
