// Questions from the menus and the display: how does an element look now, what is the size of the picture?
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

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

// Gives in which state an element of the display is for a player: on or off, or not to be seen.
//   In:  r3 element {+10 and +16 which one, +12 definition, +84 one bit for each player: on}; r4 player at this
//        console; r5 where to put whether it is on
//   Out: r3 = 0 to 3, or 4 not to be seen
// (name unconfirmed)
H3_REPLACE_STORES(82152750, hud_widget_get_state, {
    constexpr uint32_t kPlayerControlUserBytes = 108;
    constexpr uint32_t kPlayerControlUserField = 1002;  // s16 (meaning unknown)
    constexpr int32_t kGameMode3 = 3;
    uint32_t state = ctx.r3.u32, user = ctx.r4.u32, out = ctx.r5.u32;
    // From the definition to the group, and to the element in it
    uint32_t definition = objects::RawTagAddress(objects::Load32(state + 12));
    uint32_t collection = objects::Load32(definition + 48) + uint32_t(objects::Load8(state + 16)) * 68;
    uint32_t element = objects::Load32(collection + 60) + uint32_t(objects::Load16(state + 10)) * 92;
    uint32_t datum = objects::Load32(element + 16);
    if (datum == objects::kNone)
        return std::nullopt;  // reads through null
    uint32_t flags = objects::Load32(objects::RawTagAddress(datum) + 16);
    // Is it on for this player?
    uint32_t bit = (uint32_t(int32_t(objects::LoadS16(state + 84))) & objects::ShiftBit(user)) != 0 ? 1u : 0u;
    uint32_t result = 1;
    // Two flags of the widget decide it without the player: 13 and 16
    if ((flags >> 13) & 1)
        result = 2;
    else if ((flags >> 16) & 1)
        result = 0;
    // Otherwise the player's own bit does
    else if (bit)
        result = 3;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 1);
    bool allowed = true;
    // A rule can say that it is only seen when it is on (1), or only when it is off (2)
    uint16_t rule = objects::Load16(element + 30);
    if (rule == 0)
        stores.Store8(out, 0);
    else
    {
        stores.Store8(out, uint8_t(bit));
        if (rule == 1 ? bit == 0 : rule == 2 && bit != 0)
            allowed = false;
    }
    // 3: the main menu
    if (int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16)) == kGameMode3)
        bit = 0;
    if (bit && allowed)
    {
        // While something can be done here (pick up, get in...), only some elements stay
        int32_t entry = -1;
        if (int32_t(user) != -1)
            entry = objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kPlayerControlUserBytes +
                kPlayerControlUserField);
        if (entry != -1)
            allowed = (objects::Load8(element + 34) & 1) != 0;
    }
    return allowed ? result : 4u;
})

// Gives a group from a definition of the menus, and something in it. A group has two lists; the numbers of the second
// go on where the first ends.
//   In:  r3 definition; r4 group; r5 number; r6 and r7 where to put both addresses; r8 where to put which list, or
//        0
//   Out: r3 as it came
// (name unconfirmed)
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
    // Unless it is found
    stores.Store32(outElement, 0);
    stores.Store32(outSub, 0);
    if (datum == objects::kNone)
        return datum;
    // Find the widget's definition, and the group in it (80 bytes each)
    uint32_t tag = objects::RawTagAddress(datum);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return datum;
    uint32_t element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    // Each group has two lists; the first one has so many entries
    int32_t firstCount = int32_t(objects::Load32(element + 56));
    stores.Store32(outElement, element);
    uint32_t entry;
    uint8_t flag;
    // In the first list, or in the second?
    if (sub < firstCount)
        entry = objects::Load32(element + 60) + uint32_t(sub) * 84, flag = 0;
    else
        entry = objects::Load32(element + 72) + uint32_t(sub - firstCount) * 68, flag = 1;
    if (outFlag != 0)
        stores.Store8(outFlag, flag);
    stores.Store32(outSub, entry);
    return datum;
})

PPC_EXTERN_FUNC(sub_82089550);  // user_interface_shared_globals_get

namespace
{
    // Copies a number, the way the console's float registers do it: a few special NaN values change
    uint32_t ThroughFloatRegister(uint32_t bits)
    {
        // Not a number: the processor sets this bit when it moves one
        if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
            bits |= 0x00400000u;
        return bits;
    }
}

// Gives three numbers that all menus share, about how deep the picture is.
//   In:  r3, r4 and r5 where to put them
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8246F0B0, user_interface_get_shared_reals, {
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kRealThousand = 0x820336F0;  // 1000.0
    uint32_t outs[3] = { ctx.r3.u32, ctx.r4.u32, ctx.r5.u32 };
    uint32_t globals = h3::native::Call(ctx, base, sub_82089550, outs[0]);
    // Without that file: 10, 100 and 1000
    const uint32_t defaults[3] = { kRealTen, kRealHundred, kRealThousand };
    if (run == h3::native::Run::Check)
        for (uint32_t out : outs)
            if (out >= kLowestGuestAddress)
                stores.Watch(out, 4);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outs[i], ThroughFloatRegister(objects::Load32(globals ? globals + 4 + i * 4 : defaults[i])));
    return globals;
})

// Gives where a point of a menu is on the screen. Menus can have depth: what is farther away is smaller and nearer to
// the middle.
//   In:  r3 point (x, y, depth), is changed; r4 rectangle of the screen (four 16-bit numbers)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(824E4AE8, user_interface_project_point, {
    constexpr uint32_t kRealHalf = 0x82022DC0;           // 0x8202251C + 2212
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0x8202251C + 9200
    constexpr uint32_t kRealOne = 0x820221FC;            // 0x8202251C - 800
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealHundred = 0x82022BA4;  // 100.0
    uint32_t point = ctx.r3.u32, rect = ctx.r4.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    // The middle of the rectangle
    double height = objects::Single(double(objects::LoadS16(rect + 6) - objects::LoadS16(rect + 2)));
    double width = objects::Single(double(objects::LoadS16(rect + 4) - objects::LoadS16(rect + 0)));
    double half = real(kRealHalf);
    double f10 = objects::Single(height * half), f9 = objects::Single(width * half);
    uint32_t globals = h3::native::Call(ctx, base, sub_82089550, 0u);
    // How far away is the eye? Not 0: we divide by it
    double distance = real(globals ? globals + 8 : kRealHundred);
    double one = real(kRealOne);
    if (std::fabs(distance) < real(kRealTenThousandth))
        distance = one;
    if (run == h3::native::Run::Check && point >= kLowestGuestAddress)
        stores.Watch(point, 12);
    // From the eye to the point; at least 1 away, as we divide by that, too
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
    // How much smaller is it there?
    double scale = objects::Single(one / distance);
    stores.Store32(point + 8, objects::SingleBits(depth));
    double x = real(point), y = real(point + 4);
    scale = objects::Single(scale * depth);
    stores.Store32(point + 8, objects::SingleBits(objects::Single(depth - distance)));
    // And put it around the middle
    double inverse = objects::Single(one / scale);
    stores.Store32(point, objects::SingleBits(objects::Single(x * inverse + f10)));
    stores.Store32(point + 4, objects::SingleBits(objects::Single(y * inverse + f9)));
    return globals;
})

#endif
