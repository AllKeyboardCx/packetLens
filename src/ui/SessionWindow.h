#pragma once
#include <windows.h>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <set>
#include <vector>
#include "D2DContext.h"
#include "../app/App.h"
#include "../core/SessionTable.h"
#include "../core/Timeline.h"

namespace pl {

// Separate window listing aggregated flows (5-tuple), sortable, with CSV export.
class SessionWindow {
public:
    using FilterCallback = std::function<void(const std::wstring&)>;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    bool create(HWND owner, App* app, FilterCallback onFilter = {});
    void focus();
    void close();
    HWND hwnd() const { return hwnd_; }

private:
    enum class SortBy { Packets, Bytes, Duration };
    enum class SortDir { Asc, Desc };

    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void refresh();
    void applySort();
    void buildView();
    void layout();
    void paint();
    void drawToolbar();
    void drawHeaderRow();
    void drawRows();
    void drawFooter();
    void drawScrollbar();
    void scrollBy(int rows);
    void copyRow(int viewIndex);
    void exportCsv();
    int hitTest(float x, float y) const;
    int hitTestHeader(float x) const;
    int sepAt(float x) const;
    void layoutColumns();
    void resetColumns();
    void beginColumnDrag(int sep, float x);
    void dragColumn(float x);
    int visibleRows() const;
    int maxScroll() const;
    void openMenu(float x, float y, int viewIndex);
    void closeMenu();
    void applyMenu(int itemIndex);
    void selectRow(int viewIndex);
    void buildTimeline();
    void drawTimeline();
    void loadPrefs();
    void saveColumnPrefs();

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    App* app_ = nullptr;
    D2DContext g_;

    // one row of the grouped view: either an app header or a session
    struct ViewRow {
        bool group = false;
        int index = -1;
        uint32_t pid = 0;
        std::wstring app;
        uint64_t packets = 0;
        uint64_t bytes = 0;
    };

    std::vector<SessionRow> rows_;
    std::vector<ViewRow> view_;
    std::set<std::wstring> collapsed_;
    uint64_t evicted_ = 0;
    SortBy sortBy_ = SortBy::Packets;
    SortDir sortDir_ = SortDir::Desc;
    std::wstring status_;

    int scroll_ = 0;
    int hoverRow_ = -1;
    int hoverId_ = -1;

    FilterCallback onFilter_;
    bool menuOpen_ = false;
    int menuHover_ = -1;
    D2D1_RECT_F menuR_{};
    std::vector<std::wstring> menuItems_;
    std::optional<SessionRow> menuRow_;
    std::optional<SessionRow> sel_;
    std::vector<TimelineEvent> timeline_;
    bool timelineTruncated_ = false;
    float timelineH_ = 210.f;
    bool timelineDrag_ = false;
    D2D1_RECT_F timelineR_{};

    float dpi_ = 96.f;
    float w_ = 960.f;
    float h_ = 600.f;

    D2D1_RECT_F toolbarR_{};
    D2D1_RECT_F exportR_{};
    D2D1_RECT_F closeR_{};
    D2D1_RECT_F headerRowR_{};
    D2D1_RECT_F listR_{};
    D2D1_RECT_F footerR_{};

    float cA_ = 0.f;
    float cB_ = 0.f;
    float cService_ = 0.f;
    float cProto_ = 0.f;
    float cPkts_ = 0.f;
    float cBytes_ = 0.f;
    float cDur_ = 0.f;
    float cEnd_ = 0.f;

    // draggable widths: service, proto, packets, bytes, duration
    float colW_[5] = {76.f, 52.f, 64.f, 88.f, 84.f};
    float split_ = 0.5f;
    int dragSep_ = -1;
    int hoverSep_ = -1;
    float dragStartX_ = 0.f;
    float dragStartW_ = 0.f;
};

}  // namespace pl
