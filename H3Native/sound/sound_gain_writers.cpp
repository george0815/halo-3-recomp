// Sound gain writers (docs/ROADMAP.md 6.4 simulation, sound): the setter
// of a gain entry in the 68-byte records TLS slot 552 points at (no data
// array header: the slot holds the records' address), decompiled as
// H3_REPLACE_STORES (replace.h). Its only callee,
// real_clamp_minus_64_to_0 (sub_820F9790, native since Batch 17), is
// inlined as that native computes it. Names are guesses ("name
// unconfirmed").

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
    constexpr uint32_t kRealZero = 0x8202251C;     // lis -32254 (0x82020000) + 9500
    constexpr uint32_t kRealMinus64 = 0x8203AA58;  // lis -32252 (0x82040000) - 21928
}

// sound_gain_set(r3 record, r4 gain bits, f1 value, r6 slot) -> r3: the
// gain (r4 as a real clamped to -64 .. 0 by sub_820F9790: 0 at or above
// 0, -64.0 at or below -64 and for NaN) stored in word slot r6, f1 (0.0
// when below 0, NaN kept: `fcmpu; bge`) in real slot r6 + 10, and the gain
// again in word slot r6 + 5 when f1 is 0 (ordered: not for NaN). Its
// frame (stwu -96: LR at -8, back chain at -96) and the callee's
// parameter-area store (-96 + 20) are recorded (name unconfirmed).
H3_REPLACE_STORES(821FB1F0, sound_gain_set, {
    uint32_t record = objects::Load32(objects::Load32(ctx.r13.u32) + kTlsGainRecords) + ctx.r3.u32 * kGainRecordBytes;
    uint32_t sp = ctx.r1.u32;
    stores.Store32(sp - 8, uint32_t(ctx.lr));  // mflr r12; stw r12,-8(r1)
    stores.Store32(sp - 96, sp);               // stwu r1,-96(r1)
    // sub_820F9790 (real_clamp_minus_64_to_0), as its native computes it.
    uint32_t bits = ctx.r4.u32;
    stores.Store32(sp - 96 + 20, bits);  // its stw r3,20(r1)
    float input;
    std::memcpy(&input, &bits, sizeof(input));
    uint32_t gain = bits;
    if (!(double(input) > double(objects::LoadFloat(kRealMinus64))))
        gain = 0xC2800000u;  // lis r3,-15744
    else if (!(double(input) < double(objects::LoadFloat(kRealZero))))
        gain = 0;
    uint32_t slot = ctx.r6.u32;
    stores.Store32(record + slot * 4, gain);
    double value = ctx.f1.f64;
    double zero = double(objects::LoadFloat(kRealZero));
    uint32_t stored = !(value < zero) ? objects::SingleBits(value) : objects::FloatRegisterBits(objects::Load32(kRealZero));
    stores.Store32(record + (slot + 10) * 4, stored);
    if (value == zero)
        stores.Store32(record + (slot + 5) * 4, gain);
    return gain;
})
