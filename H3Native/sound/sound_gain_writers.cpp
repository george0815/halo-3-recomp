// How loud a whole class of sounds is (all voices, all music...). While somebody speaks, the rest is made softer, for
// example.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::FloatRegisterBits;
    using objects::Load32;
    using objects::SingleBits;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kTlsGainRecords = 552;
    constexpr uint32_t kGainRecordBytes = 68;
    constexpr uint32_t kRealMinus64 = 0x8203AA58;  // -64.0
}

// Sets how loud a class of sounds shall be, and in what time.
//   In:  r3 class; r4 how loud, in decibels (0 full, -64 silent); f1 how many seconds; r6 which of its settings
//   Out: r3 = how loud, kept between -64 and 0
// (name unconfirmed)
H3_REPLACE_INT(821FB1F0, sound_gain_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = Load32(Load32(ctx.r13.u32) + kTlsGainRecords) + ctx.r3.u32 * kGainRecordBytes;
    const uint32_t sp = ctx.r1.u32;
    // The original leaves this on the stack too
    Store32(sp - 8, uint32_t(ctx.lr));
    Store32(sp - 96, sp);               // stwu r1,-96(r1)
    // Keep it between -64 and 0
    uint32_t bits = ctx.r4.u32;
    Store32(sp - 96 + 20, bits);
    float input;
    std::memcpy(&input, &bits, sizeof(input));
    uint32_t gain = bits;
    if (!(double(input) > Real(kRealMinus64)))
        gain = 0xC2800000u;
    else if (!(double(input) < Real(kZero)))
        gain = 0;
    // The goal, and how long it takes to get there
    const uint32_t slot = ctx.r6.u32;
    Store32(record + slot * 4, gain);
    const double value = ctx.f1.f64;
    const double zero = Real(kZero);
    const uint32_t stored = !(value < zero) ? SingleBits(value) : FloatRegisterBits(Load32(kZero));
    Store32(record + (slot + 10) * 4, stored);
    // At once
    if (value == zero)
        Store32(record + (slot + 5) * 4, gain);
    return gain;
})
