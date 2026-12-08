// Pure geometry of the shared context menu (no render target needed).
#include "../src/ui/ContextMenu.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int gChecks = 0;
int gFail = 0;

void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFail;
        std::printf("FAIL: %s\n", what);
    }
}

bool Near(float a, float b) { return (a > b ? a - b : b - a) < 0.01f; }

}  // namespace

int main() {
    using namespace pl::menu;
    const std::vector<std::wstring> two = {L"a", L"b"};
    const std::vector<std::wstring> withSep = {L"a", L"", L"b"};

    Check(Near(Height(two), kPadV * 2.f + 2.f * kRowH), "height of two rows");
    Check(Near(Height(withSep), kPadV * 2.f + 2.f * kRowH + kSepH), "height counts separator");

    const D2D1_RECT_F bounds{0.f, 0.f, 800.f, 600.f};
    const D2D1_RECT_F r1 = Place(10.f, 10.f, kWidth, two, bounds);
    Check(Near(r1.left, 14.f) && Near(r1.top, 14.f), "places below-right of cursor");
    Check(Near(r1.right - r1.left, kWidth), "menu keeps its width");

    const D2D1_RECT_F r2 = Place(790.f, 10.f, kWidth, two, bounds);
    Check(Near(r2.right, 786.f), "flips left near the right edge");
    Check(r2.left >= bounds.left, "stays inside left edge");

    const D2D1_RECT_F r3 = Place(10.f, 590.f, kWidth, two, bounds);
    Check(Near(r3.bottom, 586.f), "flips up near the bottom edge");
    Check(r3.top >= bounds.top, "stays inside top edge");

    const D2D1_RECT_F r4 = Place(5.f, 5.f, kWidth, two, D2D1_RECT_F{20.f, 20.f, 500.f, 400.f});
    Check(Near(r4.left, 20.f) && Near(r4.top, 20.f), "clamps into a shifted bounds");

    // Hit test against r1: rows start at top + kPadV.
    const float x = r1.left + 20.f;
    Check(Hit(r1, two, x, r1.top + kPadV + 2.f) == 0, "hit first row");
    Check(Hit(r1, two, x, r1.top + kPadV + kRowH + 2.f) == 1, "hit second row");
    Check(Hit(r1, two, x, r1.top + 2.f) == -1, "padding is not a hit");
    Check(Hit(r1, two, r1.left - 5.f, r1.top + kPadV + 2.f) == -1, "outside x is not a hit");

    const D2D1_RECT_F r5 = Place(10.f, 10.f, kWidth, withSep, bounds);
    Check(Hit(r5, withSep, x, r5.top + kPadV + kRowH + 2.f) == -1, "separator is not a hit");
    Check(Hit(r5, withSep, x, r5.top + kPadV + kRowH + kSepH + 2.f) == 2, "row after separator keeps its index");

    std::printf("%d checks, %d failures\n", gChecks, gFail);
    return gFail == 0 ? 0 : 1;
}
