#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <vector>
#include "D2DContext.h"
#include "../app/App.h"
#include "../core/Filter.h"
#include "../core/FrameStore.h"

namespace pl {

// Separate top-level window listing stored frames, with filtering and CSV export.
class HistoryWindow {
public:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    bool create(HWND owner, App* app);
    void focus();
    void close();
    HWND hwnd() const { return hwnd_; }

private:
    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void layout();
    void paint();
    void rebuild();

public:
    // Called by the EDIT subclass on Enter.
    void applyFilter();
    // Pushes a filter expression into the edit box and applies it.
    void setFilterText(const std::wstring& text);

private:
    void clearFilter();
    void exportCsv();
    void exportPcap();
    void rememberFilter(const std::wstring& expr);
    void rebuildComboItems();
    void loadPrefs();
    void saveColumnPrefs();
    void copyRow(int viewIndex);
    void scrollBy(int rows);
    void drawToolbar();
    void drawHeaderRow();
    void drawRows();
    void drawScrollbar();
    void drawFooter();
    void drawDetail();
    void drawComboPopup();
    void openRowMenu(float x, float y);
    void closeRowMenu();
    void applyRowMenu(int itemIndex);
    std::wstring FrameLine(const StoredFrame& row) const;
    int sepAt(float x) const;
    void layoutColumns();
    void resetColumns();
    void beginColumnDrag(int sep, float x);
    void dragColumn(float x);
    int hitTest(float x, float y) const;
    int visibleRows() const;
    int maxScroll() const;

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    App* app_ = nullptr;
    D2DContext g_;

    HWND edit_ = nullptr;
    HFONT editFont_ = nullptr;
    HBRUSH editBrush_ = nullptr;

    FrameFilter filter_;
    std::vector<StoredFrame> view_;   // newest first, already filtered
    std::wstring filterError_;
    size_t matched_ = 0;
    size_t stored_ = 0;
    uint64_t totalSeen_ = 0;
    std::wstring status_;

    int scroll_ = 0;
    bool dragging_ = false;
    int dragStartY_ = 0;
    int dragStartRow_ = 0;
    int hoverRow_ = -1;
    int selRow_ = -1;
    uint64_t selSeq_ = 0;       // seq of the row shown in the detail pane, 0 = closed
    bool splitDrag_ = false;
    float detailH_ = 300.f;

    std::vector<std::wstring> recent_;   // MRU filter expressions
    std::vector<std::wstring> comboItems_;
    std::vector<int> comboKind_;          // >=0 preset, -1 separator, <=-2 recent index
    struct DetailHit {
        D2D1_RECT_F r{};
        std::wstring expr;
        int field = 0;
    };
    std::vector<DetailHit> detailHits_;
    int detailHover_ = -1;

    bool comboOpen_ = false;
    int comboHover_ = -1;
    int hoverId_ = -1;

    bool rowMenuOpen_ = false;
    int rowMenuHover_ = -1;
    int rowMenuRow_ = -1;
    D2D1_RECT_F rowMenuR_{};
    std::vector<std::wstring> rowMenuItems_;
    StoredFrame rowMenuFrame_{};
    bool rowMenuFrameValid_ = false;

    float dpi_ = 96.f;
    float w_ = 980.f;
    float h_ = 660.f;

    D2D1_RECT_F toolbarR_{};
    D2D1_RECT_F comboR_{};
    D2D1_RECT_F editR_{};
    D2D1_RECT_F applyR_{};
    D2D1_RECT_F clearR_{};
    D2D1_RECT_F exportR_{};
    D2D1_RECT_F exportPcapR_{};
    D2D1_RECT_F refreshR_{};
    D2D1_RECT_F errorR_{};
    D2D1_RECT_F headerRowR_{};
    D2D1_RECT_F listR_{};
    D2D1_RECT_F detailR_{};
    D2D1_RECT_F trackR_{};
    D2D1_RECT_F footerR_{};
    D2D1_RECT_F comboPopupR_{};

    // column anchors produced by drawHeaderRow() and reused by drawRows()
    float cTime_ = 0.f;
    float cDir_ = 0.f;
    float cSrc_ = 0.f;
    float cDst_ = 0.f;
    float cProto_ = 0.f;
    float cLen_ = 0.f;
    float cSeq_ = 0.f;

    // draggable column widths (DIP): time, dir, proto, len
    float timeW_ = 152.f;
    float dirW_ = 40.f;
    float protoW_ = 60.f;
    float lenW_ = 64.f;
    float split_ = 0.5f;
    int dragSep_ = -1;
    int hoverSep_ = -1;
    float dragStartX_ = 0.f;
    float dragStartW_ = 0.f;
};

}  // namespace pl
