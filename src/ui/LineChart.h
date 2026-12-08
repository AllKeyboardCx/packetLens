#pragma once
#include <vector>
#include "D2DContext.h"

namespace pl {

class LineChart {
public:
    // Draws a 60 s dual-series area chart. hoverX < 0 means no hover.
    void draw(D2DContext& g, const D2D1_RECT_F& area, const std::vector<float>& up,
              const std::vector<float>& down, float hoverX, bool active, D2D1_RECT_F* plotOut,
              int* hoverIndexOut);

    static float NiceCeiling(float v);
};

}  // namespace pl
