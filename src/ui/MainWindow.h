#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <vector>
#include "D2DContext.h"
#include "HistoryWindow.h"
#include "SessionWindow.h"
#include "LineChart.h"
#include "../app/App.h"
#include "../core/TrafficModel.h"
#include "../core/Prefs.h"

namespace pl {

class MainWindow {
public:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    bool create(HINSTANCE inst, int showCmd);
    HWND hwnd() const { return hwnd_; }
    void openFile(const std::wstring& path);

private:
    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void paint();
    void computeLayout();
    void drawBackground();
    void drawHeader();
    void toggleTheme();
    void loadThemePref();
    void drawAppRow();
    void drawAppPopup();
    void drawBpfPanel();
    void drawReplayBar();
    void exportSummary(const std::wstring& reason);
    void openHistoryWithFilter(const std::wstring& expr);
    void applyBpf();
    void drawBanner();
    void drawCards();
    void drawChart();
    void drawBottom();
    void drawStatus();
    void drawComboPopup();
    void onTimer();
    void onClick(float x, float y);
    void onMouseMove(float x, float y);
    int hitTest(float x, float y) const;
    void refreshSnapshot();

    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    D2DContext g_;
    App app_;
    LineChart chart_;
    Snapshot snap_;
    std::unique_ptr<HistoryWindow> history_;
    std::unique_ptr<SessionWindow> session_;

    float dpi_ = 96.f;
    float w_ = 1180.f;
    float h_ = 780.f;

    D2D1_RECT_F headerR_{};
    D2D1_RECT_F bannerR_{};
    D2D1_RECT_F cardsR_{};
    D2D1_RECT_F chartR_{};
    D2D1_RECT_F listR_{};
    D2D1_RECT_F protoR_{};
    D2D1_RECT_F statusR_{};
    D2D1_RECT_F startBtnR_{};
    D2D1_RECT_F comboR_{};
    D2D1_RECT_F historyBtnR_{};
    D2D1_RECT_F sessionBtnR_{};
    D2D1_RECT_F fileBtnR_{};
    D2D1_RECT_F themeBtnR_{};
    D2D1_RECT_F closeFileBtnR_{};
    D2D1_RECT_F appRowR_{};
    D2D1_RECT_F appBtnR_{};
    D2D1_RECT_F appClearR_{};
    D2D1_RECT_F appPopupR_{};
    D2D1_RECT_F bpfBtnR_{};
    D2D1_RECT_F bpfPanelR_{};
    D2D1_RECT_F bpfOkR_{};
    D2D1_RECT_F bpfCancelR_{};
    D2D1_RECT_F autoStopR_{};
    D2D1_RECT_F replayBarR_{};
    D2D1_RECT_F replayPlayR_{};
    D2D1_RECT_F replayTrackR_{};
    D2D1_RECT_F replayTimeR_{};
    D2D1_RECT_F speedR_{};
    D2D1_RECT_F elevateBtnR_{};
    D2D1_RECT_F comboPopupR_{};
    D2D1_RECT_F chartPlotR_{};

    bool themeLoaded_ = false;
    bool showBanner_ = false;
    bool showFileBanner_ = false;
    bool appOpen_ = false;
    bool bpfOpen_ = false;
    std::wstring bpfInput_;
    std::wstring bpfError_;
    int autoStopMode_ = 0;   // 0 off, 1 = 60s, 2 = 300s, 3 = 100MB, 4 = 500MB
    uint64_t liveStartMs_ = 0;
    uint64_t liveBytesBase_ = 0;
    std::wstring summaryBanner_;
    int appHover_ = -1;
    int appTick_ = 0;
    std::vector<AppInfo> apps_;
    bool showElevate_ = false;
    std::wstring bannerText_;

    int hover_ = -1;
    bool comboOpen_ = false;
    int comboHover_ = -1;
    float chartHoverX_ = -1.f;
    int chartHoverIdx_ = -1;
    int chartSpan_ = 120;          // visible samples (0.5 s each)
    bool chartDrag_ = false;
    float chartDragStartX_ = -1.f;
    float chartDragCurX_ = -1.f;
    float chartSelLo_ = -1.f;      // fractions of the plot width, -1 = none
    float chartSelHi_ = -1.f;
    std::wstring chartSelInfo_;

    double dispUp_ = 0.0;
    double dispDown_ = 0.0;
    int64_t lastTick_ = 0;
};

}  // namespace pl
