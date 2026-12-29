// Different questions about objects: how hard was it hit? What does its weapon do more of? Which effect belongs to its
// state?
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using objects::ShiftBit;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kUnits = 0x1003;  // one bit for each type of object: characters, vehicles and giants

    // Whether the first entry in a list of the object's definition {+160 how many, +164 those} is of a kind {+4}
    bool IsOfKind(PPCContext& ctx, uint32_t object, uint32_t kind)
    {
        const uint32_t definition = TagData(Load32(Data(ctx, object)));
        return int32_t(Load32(definition + 160)) > 0 && Load32(Load32(definition + 164) + 4) == kind;
    }
}

// Gives a thing (a part of the definition) for the state in which an object is.
//   In:  r3 object {+1022 where its tag is}; r4 which; r5 where to put it (only if there is something but 0)
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82352358, object_get_state_block_datum, {
    const uint32_t object = ctx.r3.u32, out = ctx.r5.u32;
    constexpr uint32_t kEntryBytes = 24;
    const uint32_t data = Data(ctx, object), tag = Load32(data + SignedShort(data + 1022)), which = Signed16(ctx.r4.u32);
    uint32_t thing = kNone;
    if (tag != kNone)
    {
        // Is there one with this number? {+20 how many, +24 those}
        const uint32_t definition = TagData(tag);
        if (int32_t(which) >= 0 && int32_t(which) < int32_t(Load32(definition + 20)))
            thing = Load32(Load32(definition + 24) + which * kEntryBytes + 20);
    }
    // The caller says by a number that isn't 0 that they want it
    if (Load32(out) != 0)
        Store32(out, thing);
    return thing != kNone;
})

// Gives a number for what somebody carries, while that is in use (its time isn't over yet).
//   In:  r3 where to put it; r4 object {+640 what they carry}; r5 what to give else
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820F52C8, object_get_timer_block_index, {
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32, otherwise = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    uint32_t number = otherwise;
    if (object != kNone && (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kUnits) != 0)
    {
        const uint32_t carried = Load32(Data(ctx, object) + 640), definition = carried != kNone ? TagData(Load32(Data(ctx, carried))) : 0;
        // Does its definition have such a number, and is there still time left?
        if (carried != kNone && Load32(definition + 536) != 0)
        {
            Call(ctx, base, object_get_timer_fraction_remaining, carried);
            if (ctx.f1.f64 != Real(kZero))
                number = Load16(Load32(definition + 540) + 4);
        }
    }
    Store16(out, number);
    return out;
})

// How hard something was hit: lightly, badly, or so that it dies or falls.
//   In:  r3 object {+364 its actor}; f1 and f2 how much its shield and its body lost; r6 where to put 0 lightly, 1 badly, 2 the worst
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82325780, object_get_range_class, {
    const uint32_t object = ctx.r3.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double shield = ctx.f1.f64, body = ctx.f2.f64;
    Store32(out, 0);
    const uint32_t data = Data(ctx, object), actorId = Load32(data + 364);
    // One controlled by the computer: their character says how much is much, if it does. One of the two numbers is enough
    const uint32_t character = actorId != kNone ? Call(ctx, base, character_get_vitality_properties, Load32(Actor(ctx, actorId) + 92)) : 0;
    if (character != 0)
    {
        if (shield > Real(character + 36) || body > Real(character + 40))
            Store32(out, 2);
        else if (shield > Real(character + 24) || body > Real(character + 28))
            Store32(out, 1);
        return ctx.r3.u32;
    }
    // Else the object's definition does. (The original compares the shield with the limit for the body)
    const uint32_t definition = TagData(Load32(data));
    if (body > Real(definition + 380))
        Store32(out, 2);
    else if (body > Real(definition + 372) || shield > Real(definition + 372))
        Store32(out, 1);
    return ctx.r3.u32;
})

// Whether an object, the vehicle it is in or the weapon it holds is of a kind. If so, doubles a number.
//   In:  r3 object {+16 what it is on, +154 its type, +582 its seat, +602 which weapon it holds, +608 its weapons}; r4 kind; r5 where the
//          number is, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251F3A0, object_scale_if_definition_matches, {
    const uint32_t object = ctx.r3.u32, kind = ctx.r4.u32, number = ctx.r5.u32;
    constexpr uint32_t kIsVehicle = 1, kNoSeat = 0xFFFF;
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (object == kNone)
        return 0;
    const uint32_t data = Data(ctx, object);
    bool isMatch = IsOfKind(ctx, object, kind);
    if (!isMatch && (ShiftBit(Signed8(Load8(data + 154))) & kUnits) != 0)
    {
        // Does it sit in a vehicle? That could itself be on another one
        if (Load16(data + 582) != kNoSeat && Load8(ObjectEntry(ctx, Load32(data + 16)) + 3) == kIsVehicle)
        {
            const uint32_t vehicle = Call(ctx, base, object_or_carrying_vehicle, Load32(data + 16));
            isMatch = vehicle != kNone && IsOfKind(ctx, vehicle, kind);
        }
        // Or is it the weapon in its hands?
        const uint32_t hand = Signed8(Load8(data + 602)), weapon = hand != kNone ? Load32(data + 608 + hand * 4) : kNone;
        if (!isMatch && weapon != kNone)
            isMatch = IsOfKind(ctx, weapon, kind);
    }
    if (isMatch && number != 0)
        StoreFloat(number, Single(Real(number) * Real(kRealTwo)));
    return isMatch;
})

// Finds a part ("region") of an object by the marker or seat it belongs to, and which look ("permutation") it has now.
//   In:  r3 object {+4 flags: 0x800 its list is 16 bytes shorter, +318 how large that is, +320 where it is}; r4 model {+160 how many parts,
//          +164 those {+5 marker, +12 looks {+6 which one}}}; r5 which marker; r6 which look; r7 where to put the part's number; r8 where to put the
//          look's number, if it is the one wanted
//   Out: r3 = address of the object's list of looks
// (name unconfirmed)
H3_REPLACE_INT(8225A2C8, object_find_seat_marker_pair, {
    const uint32_t object = ctx.r3.u32, model = ctx.r4.u32, marker = ctx.r5.u32, look = ctx.r6.u32, partOut = ctx.r7.u32, lookOut = ctx.r8.u32;
    constexpr uint32_t kHasOther = 0x800, kPartBytes = 20;
    const uint32_t data = Data(ctx, object), definition = TagData(model);
    // For each part the object's list has 8 bytes, and behind them all 2 single bytes; one of these is the look
    const int32_t bytes = Short(data + 318) - ((Load32(data + 4) & kHasOther) != 0 ? 16 : 0), parts = bytes / 10;
    const uint32_t looks = data + SignedShort(data + 320) + uint32_t(parts) * 8;
    Store32(partOut, kNone);
    Store32(lookOut, kNone);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 160)); i++)
    {
        const uint32_t part = Load32(definition + 164) + i * kPartBytes;
        if (Signed8(Load8(part + 5)) != marker)
            continue;
        Store32(partOut, i);
        // Which look does it have now? Is that the one?
        const uint32_t now = int32_t(i) < parts ? Signed8(Load8(looks + i)) : kNone;
        if (now != kNone && Signed8(Load8(Load32(part + 12) + now * 8 + 6)) == look)
            Store32(lookOut, now);
        break;
    }
    return looks;
})

#endif
