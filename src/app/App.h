#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../core/FrameStore.h"
#include "../core/PayloadStore.h"
#include "../core/SessionTable.h"
#include "../core/TrafficModel.h"
#include "../net/Adapters.h"
#include "../net/CounterSource.h"
#include "../net/PcapApi.h"
#include "../net/ProcessMap.h"

namespace pl {

enum class CaptureMode { None, Pcap, Counter, File };
enum class CaptureState { Idle, Capturing, Stopping };

struct FileSummary {
    std::wstring name;
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t tcp = 0;
    uint64_t udp = 0;
    uint64_t other = 0;
    uint64_t firstTs = 0;
    uint64_t lastTs = 0;
};

class App {
public:
    bool initialize();

    const std::vector<Adapter>& adapters() const { return adapters_; }
    int selected() const { return selected_; }
    void select(int index);

    bool pcapAvailable() const { return pcap_.available(); }
    bool elevated() const { return elevated_; }
    CaptureState state() const;
    CaptureMode mode() const;
    std::wstring lastError() const;
    const Adapter* currentAdapter() const;

    bool start();
    void stop();
    void tick(double dtSeconds);
    Snapshot snapshot() const { return model_.snapshot(); }
    const FrameStore& frames() const { return frames_; }
    const PayloadStore& payloads() const { return payloads_; }
    const SessionTable& sessions() const { return sessions_; }
    bool relaunchElevated();
    void shutdown();

    // Offline pcap mode.
    bool loadFile(const std::wstring& path);
    void closeFile();
    bool fileMode() const;
    bool fileLoading() const;
    float fileProgress() const;         // 0..1
    std::wstring fileError() const;
    FileSummary fileSummary() const;

    // Offline replay.
    bool replayReady() const;
    bool replayPlaying() const;
    float replaySpeed() const;
    double replayProgress() const;   // 0..1
    double replayElapsed() const;    // seconds into the file
    double replayDuration() const;   // total seconds
    size_t replayCount() const;
    void setReplayPlaying(bool on);
    void setReplaySpeed(float speed);
    void seekReplay(double frac);

    // Per-application capture filter (live mode).
    std::vector<AppInfo> appList() const;   // processes seen so far, bytes desc
    std::wstring appNameOf(uint32_t pid) const;
    uint32_t appFilterPid() const { return appFilter_.load(); }
    void setAppFilter(uint32_t pid);

    // Kernel-side BPF filter (live mode). Empty string disables it.
    std::wstring bpf() const;
    bool validateBpf(const std::wstring& expr, std::wstring& err) const;
    void setBpf(const std::wstring& expr);

private:
    void pcapLoop(void* handle, std::vector<uint32_t> localIps);
    void counterLoop();
    void fileLoop(std::wstring path, uint64_t totalBytes);
    void feedReplayLocked(size_t index);
    void failCapture(const std::wstring& why);
    void releaseFile();

    std::vector<Adapter> adapters_;
    int selected_ = -1;
    bool elevated_ = false;
    PcapApi pcap_;
    CounterSource counter_;
    TrafficModel model_;
    FrameStore frames_;
    PayloadStore payloads_;
    SessionTable sessions_;

    mutable std::mutex mu_;
    CaptureState state_ = CaptureState::Idle;
    CaptureMode mode_ = CaptureMode::None;
    std::wstring lastError_;
    FileSummary summary_;
    bool fileLoading_ = false;
    std::wstring fileError_;

    std::thread worker_;
    std::thread fileWorker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> fileStop_{false};
    ProcessMap procmap_;
    mutable std::mutex procMu_;
    mutable std::mutex appMu_;
    std::map<uint32_t, AppInfo> appStats_;
    std::atomic<uint32_t> appFilter_{0};
    mutable std::mutex bpfMu_;
    std::wstring bpf_;
    int64_t procRefreshMs_ = 0;
    int procLogTick_ = 0;

    struct ReplayFrame {
        StoredFrame stored;
        std::vector<uint8_t> bytes;
    };
    mutable std::mutex replayMu_;
    std::vector<ReplayFrame> replay_;
    bool replayReady_ = false;
    bool replayPlaying_ = false;
    float replaySpeed_ = 1.f;
    size_t replayPos_ = 0;
    uint64_t replayClockUs_ = 0;
    uint64_t replayFirstUs_ = 0;
    uint64_t replayLastUs_ = 0;

    std::atomic<uint64_t> fileParsed_{0};
    std::atomic<uint64_t> fileTotal_{0};
    double statsClock_ = 0.0;
};

}  // namespace pl
