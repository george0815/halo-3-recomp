// Animation state writers (docs/ROADMAP.md 6.4 simulation, animation): an
// animation state record reset, two wrapping-angle trackers, a 32-node
// pose accumulate, a channel's clamped frame set, a keyframe pair lookup
// and the cached-values refresh of an animation state, decompiled as
// H3_REPLACE_STORES (replace.h). Float steps follow the listings one
// single-precision rounding at a time; NaN per `fcmpu` + branch sense.
// 822FCDC0 / 820E97A8 inline verified natives as those compute them
// (animation_graph_get_animation 822FC408, short_to_real_scaled 820E6368),
// so no body calls anything. Float natives decline when the host is in
// flush mode (ppc::FlushModeOn: the originals turn it off first). Known
// stack writes are recorded. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500: 0.0; - 800 more: 1.0; + 18888:
    // 2 pi; + 18700: 1e-4.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kTwoPi = 0x820249C8;
    constexpr uint32_t kEpsilon = 0x8202490C;
    // lis -32134 (0x827A0000) - 11188 / - 11184: the trackers' change
    // thresholds (runtime reals, 0.0 in the image) while moving / still.
    constexpr uint32_t kThresholdMoving = 0x8279D44C;
    constexpr uint32_t kThresholdStill = 0x8279D450;
    // short_to_real_scaled's lazily set scale (real_conversions.cpp).
    constexpr uint32_t kShortScaleFlags = 0x827C88A4;
    constexpr uint32_t kShortScale = 0x827C8888;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8 (as ai_record_writers.cpp).
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // The animation an id names in a graph (animation_graph_get_animation
    // 822FC408's native, animation_graph_definitions.cpp's
    // GuestFindAnimation): s16 low half the animation (< 0: none), s16 high
    // half the inheritance list entry (-1: the graph itself; +128 count,
    // +132 48-byte entries, +12 the graph datum); +84 the 136-byte
    // animations. 0 for none.
    uint32_t FindAnimation(uint32_t graphAddress, uint32_t id)
    {
        int32_t animation = int16_t(uint16_t(id));
        if (animation < 0)
            return 0;
        int32_t inheritance = int16_t(uint16_t(id >> 16));
        uint32_t graph = graphAddress;
        if (inheritance != -1)
        {
            graph = 0;
            if (inheritance < int32_t(objects::Load32(graphAddress + 128)))
            {
                uint32_t datum = objects::Load32(objects::Load32(graphAddress + 132) + uint32_t(inheritance) * 48 + 12);
                if (datum != objects::kNone)
                    graph = objects::RawTagAddress(datum);
            }
        }
        if (graph == 0)
            return 0;
        return objects::Load32(graph + 84) + uint32_t(animation) * 136;
    }

    // 820DBB78 / 820DBCA0 (the same code on two field sets): f1 clamped
    // to [low, high] (`ble` / `bge`: a NaN f1 becomes low); when the range
    // is not a full turn (|high - low - 2 pi| < 1e-4 fails), the value
    // and last are both set to it. Else the value at valueAt moves to the
    // nearest of the clamped f1, f1 - 2 pi and f1 + 2 pi (the wrapped ones
    // only inside [low, high]; squared distance compared to |value -
    // clamped|, which is not squared: as the listing), last = that
    // target, and the value follows only when the distance is below the
    // threshold for still / moving (|last - value| >= 1e-4).
    std::optional<uint32_t> AngleTrack(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t lowAt, uint32_t highAt,
        uint32_t valueAt, uint32_t lastAt)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        uint32_t record = ctx.r3.u32;
        double f1 = ctx.f1.f64;
        Watch(stores, run, record + valueAt, 4);
        double f9 = Real(record + lowAt);
        double f0 = f1 > f9 ? f1 : f9;
        double f7 = Real(record + highAt);
        double f8 = !(f0 < f7) ? f7 : f0;
        double f10 = Real(kTwoPi);
        double f6 = Real(kEpsilon);
        double span = Single(f7 - f9);
        span = ppc::Abs(Single(span - f10));
        if (span < f6)
        {
            stores.Store32(record + lastAt, SingleBits(f8));
            stores.Store32(record + valueAt, SingleBits(f8));
            return ctx.r3.u32;
        }
        double f11 = Real(record + valueAt);
        double f13 = ppc::Abs(Single(f11 - f8));
        auto consider = [&](double candidate) {
            if (candidate < f9 || candidate > f7)
                return;
            double f12 = Single(f11 - candidate);
            f12 = Single(f12 * f12);
            if (f12 < f13)
            {
                f8 = candidate;
                f13 = f12;
            }
        };
        consider(Single(f1 - f10));
        consider(Single(f1 + f10));
        double moved = ppc::Abs(Single(Real(record + lastAt) - f11));
        bool moving = !(moved < f6);
        stores.Store32(record + lastAt, SingleBits(f8));
        double threshold = Real(moving ? kThresholdMoving : kThresholdStill);
        if (f13 < threshold)
            stores.Store32(record + valueAt, SingleBits(f8));
        return ctx.r3.u32;
    }
}

// animation_state_record_reset(r3 record) -> r3 as it came: +0 / +4 =
// NONE, u16 +8 / +10 = -1, u16 +12 = 0, byte +14 = 0; two pairs u16
// +32 / +34, +36 / +38 = -1 with u16 +40 / +42 = 0 (interleaved as the
// loop stores them); u16 +44 / +46 / +48 = 0, byte +50 = 0; +20 = 1.0,
// +24 / +28 = 0.0 (name unconfirmed).
H3_REPLACE_STORES(820DB528, animation_state_record_reset, {
    uint32_t record = ctx.r3.u32;
    stores.Store32(record + 0, objects::kNone);
    stores.Store32(record + 4, objects::kNone);
    stores.Store16(record + 8, 0xFFFF);
    stores.Store16(record + 10, 0xFFFF);
    stores.Store16(record + 12, 0);
    stores.Store8(record + 14, 0);
    for (uint32_t i = 0; i < 2; i++)
    {
        stores.Store16(record + 32 + 4 * i, 0xFFFF);
        stores.Store16(record + 34 + 4 * i, 0xFFFF);
        stores.Store16(record + 40 + 2 * i, 0);
    }
    stores.Store16(record + 44, 0);
    stores.Store16(record + 46, 0);
    stores.Store16(record + 48, 0);
    stores.Store8(record + 50, 0);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    stores.Store32(record + 20, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    stores.Store32(record + 24, zero);
    stores.Store32(record + 28, zero);
    return ctx.r3.u32;
})

// angle_tracker_update_20 (r3 record, f1 angle) -> r3 as it came:
// AngleTrack on range +36 / +40, value +20, last +28 (name unconfirmed).
H3_REPLACE_STORES(820DBB78, angle_tracker_update_20, {
    return AngleTrack(ctx, stores, run, 36, 40, 20, 28);
})

// angle_tracker_update_24 (r3 record, f1 angle) -> r3 as it came:
// AngleTrack on range +44 / +48, value +24, last +32 (name unconfirmed).
H3_REPLACE_STORES(820DBCA0, angle_tracker_update_24, {
    return AngleTrack(ctx, stores, run, 44, 48, 24, 32);
})

// node_poses_accumulate(r3 owner, r4 index, r5 source) -> r3 as it came:
// when the owner's +28 block is set and r4 < its u32 +0 count, the
// 1024-byte entry r4 of its +4 array (32 nodes x 8 reals) += the source's
// 32 x 8 reals, one fadds per real (operand order as listed: real 3 of
// each node is dest + source, the others source + dest). r5 goes through
// the caller's parameter area (std r5,32(r1); lwz 36(r1)): recorded
// (name unconfirmed).
H3_REPLACE_STORES(822F8AE8, node_poses_accumulate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 32, ctx.r5.u64);
    uint32_t block = objects::Load32(ctx.r3.u32 + 28);
    if (block == 0)
        return ctx.r3.u32;
    if (!(ctx.r4.u32 < objects::Load32(block)))
        return ctx.r3.u32;
    uint32_t dest = objects::Load32(block + 4) + (ctx.r4.u32 << 10);
    uint32_t source = ctx.r5.u32;
    StoreOverlay memory(stores);
    for (uint32_t node = 0; node < 32; node++)
    {
        uint32_t d = dest + node * 32, s = source + node * 32;
        for (uint32_t o = 0; o < 32; o += 4)
        {
            double sum = o == 12 ? Single(Real(memory, d + o) + Real(memory, s + o))
                                 : Single(Real(memory, s + o) + Real(memory, d + o));
            memory.Store32(d + o, SingleBits(sum));
        }
    }
    return ctx.r3.u32;
})

// animation_channel_set_frame_clamped(r3 channel, f1 frame) -> r3: the
// channel's animation (graph = the tag in slot +0, id +8: 822FC408) ->
// +20 = f1 clamped to [0, frame count - 1] (s16 +16 of the animation),
// picked through stack slots as the original does (`bgt`: NaN -> 0.0).
// r3 = the animation. Declines when there is none (the original reads
// address 16). Its frame (LR, r31 at -16, back chain at -112), f1 in the
// caller's parameter area (+28), 0.0 at -32 and count - 1 at -24 (std,
// then stfs over its high word) are recorded (name unconfirmed).
H3_REPLACE_STORES(822FCDC0, animation_channel_set_frame_clamped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t channel = ctx.r3.u32;
    uint32_t animation = 0;
    if (objects::Load16(channel + 10) < 0x8000)
        animation = FindAnimation(objects::RawTagAddress(objects::Load32(channel + 0)), objects::Load32(channel + 8));
    if (animation == 0)
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(sp - 112, sp);
    uint32_t frameBits = SingleBits(ctx.f1.f64);
    stores.Store32(sp + 28, frameBits);
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    double zero = Real(kRealZero);
    stores.Store32(sp - 32, zeroBits);
    int32_t last = int32_t(objects::LoadS16(animation + 16)) - 1;
    stores.Store64(sp - 24, uint64_t(int64_t(last)));
    double lastFrame = Single(double(int64_t(last)));
    uint32_t lastBits = SingleBits(lastFrame);
    stores.Store32(sp - 24, lastBits);
    // fcmpu f1, 0.0; bgt: the f1 slot (+28), else the 0.0 slot (-32);
    // then fcmpu slot, count - 1; blt: kept, else the -24 slot.
    uint32_t pickedBits = ctx.f1.f64 > zero ? frameBits : zeroBits;
    float pickedValue;
    std::memcpy(&pickedValue, &pickedBits, sizeof(pickedValue));
    if (!(double(pickedValue) < lastFrame))
        pickedBits = lastBits;
    stores.Store32(channel + 20, objects::FloatRegisterBits(pickedBits));
    return animation;
})

// animation_keyframe_get_pair(r3 out, r4 record, r5 index, r6 real out or
// null) -> r3 as it came: when r6 is set, *r6 = short_to_real_scaled of
// the s16 at r4 + 40 + 2 x r5 (820E6368, inlined as its native) when the
// u16 at r4 + 34 + 4 x r5 is below 0x8000, else 0.0; then out's u16 +0 /
// +2 = the u16 pair at r4 + 32 + 4 x r5. Declines while the scale is
// unset (the original's callee sets it). __savegprlr_28 and the back
// chain (-128) are recorded, not 820E6368's own frame (a native) (name
// unconfirmed).
H3_REPLACE_STORES(820E97A8, animation_keyframe_get_pair, {
    uint32_t out = ctx.r3.u32, record = ctx.r4.u32, index = ctx.r5.u32, realOut = ctx.r6.u32;
    bool scaled = realOut != 0 && objects::Load16(record + 4 * index + 34) < 0x8000;
    if (scaled && (objects::Load32(kShortScaleFlags) & 1) == 0)
        return std::nullopt;
    SaveGprLr(stores, ctx, 28);
    stores.Store32(ctx.r1.u32 - 128, ctx.r1.u32);
    StoreOverlay memory(stores);
    if (realOut != 0)
    {
        if (scaled)
        {
            double value = double(float(double(objects::LoadS16(record + 2 * (index + 20)))));
            float result = float(value * Real(kShortScale));
            memory.Store32(realOut, SingleBits(double(result)));
        }
        else
        {
            memory.Store32(realOut, objects::FloatRegisterBits(objects::Load32(kRealZero)));
        }
    }
    uint32_t pair = record + 4 * (index + 8);
    uint16_t low = memory.Load16(pair + 0), high = memory.Load16(pair + 2);
    memory.Store16(out + 0, low);
    memory.Store16(out + 2, high);
    return ctx.r3.u32;
})

// animation_cached_values_update(r3 state, r4 mask) -> r3 as it came:
// update = (+64 wanted & ~+60 valid) & r4. Bits 0x60: +32 / +36 / +40 =
// the +8 source's reals +44 / +48 / +28; bits 0x708: +24 = the +0
// source's real +28, +44 = its s32 +40 as a real (std -16(r1), fcfid,
// frsp), +48 / +52 = its reals +32 / +36; bit 0x4: +60 = valid | update,
// +20 = single(ticks % ticks per second) x seconds per tick (game time
// globals +12 / s16 +4 / +8; divw by 0 gives 0 as recompiled), else +60
// = valid | update at the end. The -16 spills are recorded (name
// unconfirmed).
H3_REPLACE_STORES(82300598, animation_cached_values_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r3.u32;
    StoreOverlay memory(stores);
    auto copyReal = [&](uint32_t to, uint32_t from) { memory.Store32(to, objects::FloatRegisterBits(memory.Load32(from))); };
    uint32_t valid = memory.Load32(state + 60);
    uint32_t update = (memory.Load32(state + 64) & ~valid) & ctx.r4.u32;
    if (update == 0)
    {
        memory.Store32(state + 60, valid | update);
        return ctx.r3.u32;
    }
    if ((update & 0x60) != 0)
    {
        uint32_t source = memory.Load32(state + 8);
        copyReal(state + 32, source + 44);
        copyReal(state + 36, source + 48);
        copyReal(state + 40, source + 28);
    }
    if ((update & 1800) != 0)
    {
        uint32_t source = memory.Load32(state + 0);
        copyReal(state + 24, source + 28);
        int32_t count = int32_t(memory.Load32(source + 40));
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(count)));
        memory.Store32(state + 44, SingleBits(Single(double(int64_t(count)))));
        copyReal(state + 48, source + 32);
        copyReal(state + 52, source + 36);
    }
    if ((update & 4) == 0)
    {
        memory.Store32(state + 60, valid | update);
        return ctx.r3.u32;
    }
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t ticksPerSecond = int32_t(int16_t(memory.Load16(time + 4)));
    double secondsPerTick = Real(memory, time + 8);
    int32_t ticks = int32_t(memory.Load32(time + 12));
    memory.Store32(state + 60, valid | update);
    int32_t quotient = (ticksPerSecond == 0 || (ticks == INT32_MIN && ticksPerSecond == -1)) ? 0 : ticks / ticksPerSecond;
    int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(ticksPerSecond));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(remainder)));
    double f13 = Single(double(int64_t(remainder)));
    memory.Store32(state + 20, SingleBits(Single(f13 * secondsPerTick)));
    return ctx.r3.u32;
})
