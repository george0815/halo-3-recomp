// How loud a whole class of sounds is (all voices, all music...). While somebody speaks, the rest is made softer, for
// example.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr uint32_t kTlsGainRecords = 552;
    constexpr uint32_t kGainRecordBytes = 68;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMinus64 = 0x8203AA58;  // -64.0
}

// Sets how loud a class of sounds shall be, and in what time.
//   In:  r3 class; r4 how loud, in decibels (0 full, -64 silent); f1 how many seconds; r6 which of its settings
//   Out: r3 = how loud, kept between -64 and 0
// (name unconfirmed)
H3_REPLACE_STORES(821FB1F0, sound_gain_set, {
    uint32_t record = objects::Load32(objects::Load32(ctx.r13.u32) + kTlsGainRecords) + ctx.r3.u32 * kGainRecordBytes;
    uint32_t sp = ctx.r1.u32;
    // What the original function leaves on the stack
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store32(sp - 96, sp);               // stwu r1,-96(r1)
    // Keep it between -64 and 0
    uint32_t bits = ctx.r4.u32;
    stores.Store32(sp - 96 + 20, bits);
    float input;
    std::memcpy(&input, &bits, sizeof(input));
    uint32_t gain = bits;
    if (!(double(input) > double(objects::LoadFloat(kRealMinus64))))
        gain = 0xC2800000u;
    else if (!(double(input) < double(objects::LoadFloat(kRealZero))))
        gain = 0;
    // The goal, and how long it takes to get there
    uint32_t slot = ctx.r6.u32;
    stores.Store32(record + slot * 4, gain);
    double value = ctx.f1.f64;
    double zero = double(objects::LoadFloat(kRealZero));
    uint32_t stored = !(value < zero) ? objects::SingleBits(value) : objects::FloatRegisterBits(objects::Load32(kRealZero));
    stores.Store32(record + (slot + 10) * 4, stored);
    // At once
    if (value == zero)
        stores.Store32(record + (slot + 5) * 4, gain);
    return gain;
})
