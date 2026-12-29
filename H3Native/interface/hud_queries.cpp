// Questions from the menus and the display: how does an element look now, what is the size of the picture?
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;
}

// Gives in which state an element of the display is for a player: on or off, or not to be seen.
//   In:  r3 element {+10 and +16 which one, +12 definition, +84 one bit for each player: on}; r4 player at this console; r5 where to put
//          whether it is on
//   Out: r3 = 0 to 3, or 4 not to be seen
// (name unconfirmed)
H3_REPLACE_INT(82152750, hud_widget_get_state, {
    const uint32_t element = ctx.r3.u32, user = ctx.r4.u32, isOnOut = ctx.r5.u32;
    constexpr uint32_t kGroupBytes = 68, kEntryBytes = 92, kUserBytes = 108, kIsAlwaysTwo = 0x2000, kIsAlwaysZero = 0x10000, kMainMenu = 3;
    constexpr uint32_t kOnlyWhenOn = 1, kOnlyWhenOff = 2;
    // From the definition to the group, and to the entry in it {+16 its tag, +30 when it is seen, +34 flags}
    const uint32_t group = Load32(TagData(Load32(element + 12)) + 48) + Load8(element + 16) * kGroupBytes,
                   entry = Load32(group + 60) + Load16(element + 10) * kEntryBytes;
    const uint32_t tag = Load32(entry + 16), flags = Load32((tag != kNone ? TagData(tag) : 0) + 16), rule = Load16(entry + 30);
    bool isOn = (SignedShort(element + 84) & ShiftBit(user)) != 0;
    // Two flags decide it without the player
    const uint32_t state = (flags & kIsAlwaysTwo) != 0 ? 2 : (flags & kIsAlwaysZero) != 0 ? 0 : isOn ? 3 : 1;
    Store8(isOnOut, rule != 0 && isOn);
    bool isSeen = !(rule == kOnlyWhenOn && !isOn) && !(rule == kOnlyWhenOff && isOn);
    if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == kMainMenu)
        isOn = false;
    if (isOn && isSeen && user != kNone)
    {
        // While something can be done here (pick up, get in...), only some elements stay
        const uint32_t action = SignedShort(TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kUserBytes + 1002);
        if (action != kNone)
            isSeen = (Load8(entry + 34) & 1) != 0;
    }
    return isSeen ? state : 4;
})

// Gives a group from a definition of the menus, and something in it. A group has two lists; the numbers of the second go on where the first
// ends.
//   In:  r3 definition's tag; r4 group; r5 number; r6 and r7 where to put both addresses; r8 where to put which list, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82472968, tag_get_block_element_pair, {
    const uint32_t tag = ctx.r3.u32, groupIndex = ctx.r4.u32, index = ctx.r5.u32, groupOut = ctx.r6.u32, entryOut = ctx.r7.u32, listOut = ctx.r8.u32;
    constexpr uint32_t kGroupBytes = 80, kFirstBytes = 84, kSecondBytes = 68;
    // 0, unless it is found
    Store32(groupOut, 0);
    Store32(entryOut, 0);
    if (tag == kNone)
        return tag;
    const uint32_t definition = TagData(tag);
    if (int32_t(groupIndex) < 0 || int32_t(groupIndex) >= int32_t(Load32(definition)))
        return tag;
    // {+56 how many are in the first list, +60 that, +72 the second list}
    const uint32_t group = Load32(definition + 4) + groupIndex * kGroupBytes, inFirst = Load32(group + 56);
    Store32(groupOut, group);
    const bool isInSecond = int32_t(index) >= int32_t(inFirst);
    if (listOut != 0)
        Store8(listOut, isInSecond);
    Store32(entryOut, isInSecond ? Load32(group + 72) + (index - inFirst) * kSecondBytes : Load32(group + 60) + index * kFirstBytes);
    return tag;
})

H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8246F0B0, user_interface_get_shared_reals);

// Gives three numbers that all menus share, about how deep the picture is.
//   In:  r3, r4 and r5 where to put them
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8246F0B0, user_interface_get_shared_reals, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    // Without that file: 10, 100 and 1000
    const uint32_t outs[3] = {first, second, third}, usual[3] = {0x82022850, 0x82022BA4, 0x820336F0};
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(outs[i], Real(globals != 0 ? globals + 4 + i * 4 : usual[i]));
    return ctx.r3.u32;
})

// Gives where a point of a menu is on the screen. Menus can have depth: what is farther away is smaller and nearer to the middle.
//   In:  r3 point (x, y, depth), is changed; r4 rectangle of the screen (16-bit numbers: top, left, bottom, right)
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824E4AE8, user_interface_project_point, {
    const uint32_t point = ctx.r3.u32, rectangle = ctx.r4.u32;
    constexpr uint32_t kMinusOne = 0x82032938;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The middle of the rectangle. The original leaves both sizes on the stack; so do we
    const uint32_t width = SignedShort(rectangle + 6) - SignedShort(rectangle + 2), height = SignedShort(rectangle + 4) - SignedShort(rectangle);
    const uint32_t nearestOut = frame.Address(16), distanceOut = frame.Address(0), farthestOut = frame.Address(8);
    Store64(nearestOut, uint64_t(int64_t(int32_t(width))));
    Store64(farthestOut, uint64_t(int64_t(int32_t(height))));
    const double middleX = Single(ToReal(width) * Real(kHalf)), middleY = Single(ToReal(height) * Real(kHalf));
    // How far away is the eye? Not 0: we divide by it
    Call(ctx, base, user_interface_get_shared_reals, nearestOut, distanceOut, farthestOut);
    const double given = Real(distanceOut), distance = ppc::Abs(given) < Real(kAlmostNothing) ? Real(kOne) : given;
    // From the eye to the point; at least 1 away, as we divide by that, too
    double depth = Single(Real(point + 8) + distance);
    if (depth < Real(kZero))
        depth = depth > Real(kMinusOne) ? Real(kMinusOne) : depth;
    else if (!(depth > Real(kOne)))
        depth = Real(kOne);
    StoreFloat(point + 8, Single(depth - distance));
    // How much smaller is it there? Then put it around the middle
    const double smaller = Single(Real(kOne) / Single(Single(Real(kOne) / distance) * depth));
    StoreFloat(point, Single(Real(point) * smaller + middleX));
    StoreFloat(point + 4, Single(Real(point + 4) * smaller + middleY));
    return ctx.r3.u32;
})

#endif
