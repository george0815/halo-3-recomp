// HUD and user interface queries (game state in guest memory, tags read
// the way the originals read them), decompiled (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). Names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;
}

// hud_widget_get_state(r3 widget state, r4 user index, r5 out u8) -> 0-4:
// the widget's definition (tag +12; its +48 block (68 bytes) element at
// u8 +16, whose +60 block (92 bytes) element at u16 +10) names a tag
// (+16, NONE: reads through null) with flags (+16): bit 13 gives 2, else
// bit 16 gives 0, else 3 when bit r4 of the state's s16 +84 is set, else
// 1. out gets that bit (0 when the element's u16 +30 is 0). 4 instead
// when the element's u16 +30 rules it out (1: the bit clear; 2: the bit
// set), or, while the bit is set and the game mode (game globals +16)
// isn't 3, the user's player control entry (TLS 120: + r4 * 108 + 1002)
// isn't NONE and the element's +34 bit 0 is clear (name unconfirmed).
H3_REPLACE_STORES(82152750, hud_widget_get_state, {
    constexpr uint32_t kPlayerControlUserBytes = 108;
    constexpr uint32_t kPlayerControlUserField = 1002;  // s16 (meaning unknown)
    constexpr int32_t kGameMode3 = 3;
    uint32_t state = ctx.r3.u32, user = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t definition = objects::RawTagAddress(objects::Load32(state + 12));
    uint32_t collection = objects::Load32(definition + 48) + uint32_t(objects::Load8(state + 16)) * 68;
    uint32_t element = objects::Load32(collection + 60) + uint32_t(objects::Load16(state + 10)) * 92;
    uint32_t datum = objects::Load32(element + 16);
    if (datum == objects::kNone)
        return std::nullopt;  // reads through null
    uint32_t flags = objects::Load32(objects::RawTagAddress(datum) + 16);
    uint32_t bit = (uint32_t(int32_t(objects::LoadS16(state + 84))) & objects::ShiftBit(user)) != 0 ? 1u : 0u;
    uint32_t result = 1;
    if ((flags >> 13) & 1)
        result = 2;
    else if ((flags >> 16) & 1)
        result = 0;
    else if (bit)
        result = 3;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 1);
    bool allowed = true;
    uint16_t rule = objects::Load16(element + 30);
    if (rule == 0)
        stores.Store8(out, 0);
    else
    {
        stores.Store8(out, uint8_t(bit));
        if (rule == 1 ? bit == 0 : rule == 2 && bit != 0)
            allowed = false;
    }
    if (int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16)) == kGameMode3)
        bit = 0;
    if (bit && allowed)
    {
        int32_t entry = -1;
        if (int32_t(user) != -1)
            entry = objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kPlayerControlUserBytes +
                kPlayerControlUserField);
        if (entry != -1)
            allowed = (objects::Load8(element + 34) & 1) != 0;
    }
    return allowed ? result : 4u;
})

// tag_get_block_element_pair(r3 tag datum, r4 index, r5 sub index, r6
// out element, r7 out sub element, r8 out u8 or null) -> r3: zeroes both
// outs; for a tag (by tag table slot) whose own +0 block (count, address;
// 80-byte elements) has element r4, stores it, then sub index r5 picks an
// entry of its +60 block (84 bytes; *r8 = 0) below its +56 count, else of
// its +72 block (68 bytes, index less that count; *r8 = 1) (name
// unconfirmed; user interface code).
H3_REPLACE_STORES(82472968, tag_get_block_element_pair, {
    uint32_t datum = ctx.r3.u32, outElement = ctx.r6.u32, outSub = ctx.r7.u32, outFlag = ctx.r8.u32;
    int32_t index = int32_t(ctx.r4.u32), sub = int32_t(ctx.r5.u32);
    if (run == h3::native::Run::Check)
    {
        for (uint32_t out : { outElement, outSub })
            if (out >= kLowestGuestAddress)
                stores.Watch(out, 4);
        if (outFlag >= kLowestGuestAddress)
            stores.Watch(outFlag, 1);
    }
    stores.Store32(outElement, 0);
    stores.Store32(outSub, 0);
    if (datum == objects::kNone)
        return datum;
    uint32_t tag = objects::RawTagAddress(datum);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return datum;
    uint32_t element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    int32_t firstCount = int32_t(objects::Load32(element + 56));
    stores.Store32(outElement, element);
    uint32_t entry;
    uint8_t flag;
    if (sub < firstCount)
        entry = objects::Load32(element + 60) + uint32_t(sub) * 84, flag = 0;
    else
        entry = objects::Load32(element + 72) + uint32_t(sub - firstCount) * 68, flag = 1;
    if (outFlag != 0)
        stores.Store8(outFlag, flag);
    stores.Store32(outSub, entry);
    return datum;
})

PPC_EXTERN_FUNC(sub_82089550);  // user_interface_shared_globals_get (native, game_globals_queries.cpp)

namespace
{
    // A float copied through a float register (lfs / stfs as recompiled:
    // float -> double -> float): a signaling NaN comes back quiet.
    uint32_t ThroughFloatRegister(uint32_t bits)
    {
        if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
            bits |= 0x00400000u;
        return bits;
    }
}

// user_interface_get_shared_reals(r3, r4, r5 out reals) -> the shared
// globals ('wigl', user_interface_shared_globals_get): its reals +4, +8,
// +12 into the outs, or without it 10, 100, 1000 (lis -32254 = 0x82020000
// + 11172 = 0x82022BA4 (100), - 852 = 0x82022850 (10); lis -32253 =
// 0x82030000 + 14064 = 0x820336F0 (1000)) (name unconfirmed).
H3_REPLACE_STORES(8246F0B0, user_interface_get_shared_reals, {
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealHundred = 0x82022BA4;
    constexpr uint32_t kRealThousand = 0x820336F0;
    uint32_t outs[3] = { ctx.r3.u32, ctx.r4.u32, ctx.r5.u32 };
    uint32_t globals = h3::native::Call(ctx, base, sub_82089550, outs[0]);
    const uint32_t defaults[3] = { kRealTen, kRealHundred, kRealThousand };
    if (run == h3::native::Run::Check)
        for (uint32_t out : outs)
            if (out >= kLowestGuestAddress)
                stores.Watch(out, 4);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[i], ThroughFloatRegister(objects::Load32(globals ? globals + 4 + i * 4 : defaults[i])));
    return globals;
})

// user_interface_project_point(r3 point in/out, r4 rect s16[4]) -> the
// shared globals (user_interface_get_shared_reals's r3): depth +8 moves
// by the shared globals' second real d (100 without; 1 when |d| < 0.0001
// = 0x8202490C) and is kept at most -1 (0x82032938: lis -32253 =
// 0x82030000 + 10552) below 0 or at least 1 above; then x / y scale by
// 1 / ((1 / d) x depth) around half the rect's sizes (+6 - +2, +4 - +0;
// 0.5 = 0x82022DC0) and depth loses d (name unconfirmed).
H3_REPLACE_STORES(824E4AE8, user_interface_project_point, {
    constexpr uint32_t kRealHalf = 0x82022DC0;           // 0x8202251C + 2212
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0x8202251C + 9200
    constexpr uint32_t kRealOne = 0x820221FC;            // 0x8202251C - 800
    constexpr uint32_t kRealZero = 0x8202251C;           // lis -32254 = 0x82020000 + 9500
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kRealHundred = 0x82022BA4;
    uint32_t point = ctx.r3.u32, rect = ctx.r4.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double height = objects::Single(double(objects::LoadS16(rect + 6) - objects::LoadS16(rect + 2)));
    double width = objects::Single(double(objects::LoadS16(rect + 4) - objects::LoadS16(rect + 0)));
    double half = real(kRealHalf);
    double f10 = objects::Single(height * half), f9 = objects::Single(width * half);
    uint32_t globals = h3::native::Call(ctx, base, sub_82089550, 0u);
    double distance = real(globals ? globals + 8 : kRealHundred);
    double one = real(kRealOne);
    if (std::fabs(distance) < real(kRealTenThousandth))
        distance = one;
    if (run == h3::native::Run::Check && point >= kLowestGuestAddress)
        stores.Watch(point, 12);
    double depth = objects::Single(real(point + 8) + distance);
    stores.Store32(point + 8, objects::SingleBits(depth));
    if (depth < real(kRealZero))
    {
        double limit = real(kRealMinusOne);
        if (depth > limit)
            depth = limit;
    }
    else if (!(depth > one))
        depth = one;
    double scale = objects::Single(one / distance);
    stores.Store32(point + 8, objects::SingleBits(depth));
    double x = real(point), y = real(point + 4);
    scale = objects::Single(scale * depth);
    stores.Store32(point + 8, objects::SingleBits(objects::Single(depth - distance)));
    double inverse = objects::Single(one / scale);
    stores.Store32(point, objects::SingleBits(objects::Single(x * inverse + f10)));
    stores.Store32(point + 4, objects::SingleBits(objects::Single(y * inverse + f9)));
    return globals;
})

#endif
