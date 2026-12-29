// pile_of_views.h: views that are drawn inside each other, such as the menu over the picture of the game.
#pragma once

#include "objects/call_helpers.h"
#include "types/variables_drawing.h"

#include <cstdint>

namespace h3::native::render
{
    inline constexpr uint32_t kDeepestView = 3;  // no more than four views lie on top of each other

    // Lays a view onto the pile, or takes the uppermost away. Whichever is on top then prepares the chip (function 1 of a view)
    inline void PushView(PPCContext& ctx, uint8_t* base, uint32_t view)
    {
        using namespace objects::call_helpers;
        const int32_t depth = int32_t(objects::Load32(vars::kDrawingDepth));
        if (depth >= int32_t(kDeepestView))
            return;
        Store32(vars::kDrawingDepth, uint32_t(depth + 1));
        Store32(vars::kDrawnViews + uint32_t(depth + 1) * 4, view);
        CallMethod(ctx, base, view, 4);
    }
    inline void PopView(PPCContext& ctx, uint8_t* base)
    {
        using namespace objects::call_helpers;
        const uint32_t depth = objects::Load32(vars::kDrawingDepth) - 1;
        Store32(vars::kDrawingDepth, depth);
        if (int32_t(depth) < 0)
            return;
        const uint32_t view = objects::Load32(vars::kDrawnViews + depth * 4);
        CallMethod(ctx, base, view, 4);
    }
}
