// Some functions about the state of an animation that other files need, too. (The code is in
// objects/animation_blend_writers.cpp and animation_update_writers.cpp.)
//
// They store through the caller's StoreOverlay, so that both see what the other one has changed. Those that get a
// PPCContext leave the same registers on the stack as the original does when it is called. No value means: the
// caller has to let its original function do the work.

#pragma once

#include "cseries/store_overlay.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace h3::native::objects::animation_calls
{
    // Clears the state of an animation
    void StateRecordClear(cseries::StoreOverlay& memory, uint32_t record);

    // Compares two states of an animation: a bit for each thing that is different
    void StateCompare16(cseries::StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b);

    // The same with the time. The original calls a function for this, which leaves some registers on the stack;
    // so do we. No value: let the original function handle it
    std::optional<uint32_t> StateCompare(cseries::StoreOverlay& memory, const PPCContext& ctx);

    // Copies the state of an animation into a shorter form. The original calls a function for this, which leaves some
    // registers on the stack; so do we. No value: let the original function handle it
    std::optional<uint32_t> StateExport(cseries::StoreOverlay& memory, const PPCContext& ctx);
}
