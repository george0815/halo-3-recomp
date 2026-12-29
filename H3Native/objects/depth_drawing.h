// What must be set before triangles are drawn that only change how far away the picture's points are.

#pragma once

#include "objects/call_helpers.h"

#include <bit>
#include <cstdint>

PPC_EXTERN_FUNC(sub_821689E8);  // device_set_depth_test_enable
PPC_EXTERN_FUNC(sub_82168A58);  // device_set_slope_scaled_depth_bias
PPC_EXTERN_FUNC(sub_82168B00);  // device_set_depth_bias

namespace h3::native::objects::call_helpers
{
    // Tells the graphics chip that what is drawn next isn't hidden by what is in front of it, unless it knows already. The same as
    // rasterizer_set_depth_mode with way 2. (kIsSmall: 1 when depths are counted from far to near, then all signs are the other way)
    inline void PrepareDepthDrawing(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kIsSmall = 0x828C46BC, kSetUpFor = 0x828C46AF, kState = 0x8281DAB0, kReady = 2;
        constexpr uint32_t kScale = 0x828C46D0, kSmallScale = 0x82032938;
        const uint32_t small = Load8(kIsSmall);
        const double scale = Real(kScale), own = Real(small != 0 ? kSmallScale : kOne);
        if (Load32(kState) == kReady && small == Load8(kSetUpFor))
            return;
        const uint32_t device = Load32(kDevice);
        Store8(kSetUpFor, small);
        Store32(kState, kReady);
        Call(ctx, base, sub_821689E8, device, 0u);
        const uint32_t both = std::bit_cast<uint32_t>(float(scale * own));  // a float's bits, in a register for whole numbers
        Call(ctx, base, sub_82168A58, Load32(kDevice), both);
        Call(ctx, base, sub_82168B00, Load32(kDevice), both);
    }
}
