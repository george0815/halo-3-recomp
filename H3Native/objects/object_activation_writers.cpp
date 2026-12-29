// Waking objects up. An object that lies still "sleeps": the game doesn't work it out in each tick. When something happens
// to it, it has to wake up, with all that is on it.
//
// Objects can be on each other (a gun in a hand, a driver in a car): +16 is the one it is on, +12 the first one on it, +8
// the next one beside it. So most of these functions call themselves for what is on an object.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820EDF58, animation_layers_move_on);
H3_GAME_FUNCTION(8220E208, object_tree_gather);
H3_GAME_FUNCTION(8231D4E0, object_tree_wake);
H3_GAME_FUNCTION(8234BB00, unit_get_controlling_unit);
H3_GAME_FUNCTION(82351028, unit_get_trackable_target);
H3_GAME_FUNCTION(82358CF8, object_tree_devices_wake);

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

// Wakes an object and all that is on it, as far as they are characters or vehicles.
//   In:  r3 object
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(8231D4E0, object_tree_wake, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kMovingTypes = 0x1803;  // one bit for each type: bipeds, vehicles, creatures and giants
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if ((ShiftBit(Load8(entry + 3)) & kMovingTypes) != 0)
        Call(ctx, base, object_wake, object);
    // The same for all that is on it {+8 the next one beside, +12 the first one on it}
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
        Call(ctx, base, object_tree_wake, child);
    return kNone;
})

// Wakes an object with all it belongs to: from the outermost one down.
//   In:  r3 object
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820E3070, object_family_wake, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kIsActive = 1, kNeedsRoom = 4, kIsOnSomething = 0x80;
    GuestFrame frame(ctx, base, 16);
    uint32_t outermost = object;
    if ((Load8(ObjectEntry(ctx, object) + 2) & kIsOnSomething) != 0)
    {
        // Go up, always to the one that it is on {+16}
        outermost = kNone;
        for (uint32_t at = object; at != kNone; at = Load32(Data(ctx, at) + 16))
            outermost = at;
    }
    // Wake it, and note that somebody has to find out again in which room it is
    const uint32_t entry = ObjectEntry(ctx, outermost);
    if ((Load8(entry + 2) & kIsActive) != 0)
    {
        Call(ctx, base, object_wake, outermost);
        Store8(entry + 2, Load8(entry + 2) | kNeedsRoom);
    }
    return Call(ctx, base, object_tree_wake, outermost);
})

// Notes that an object has moved just now, and wakes it.
//   In:  r3 object {+160 physics body, +168 when it moved, +172 flags: 0x200 only an animation moves it, +336 where its animation is}
//   Out: r3 = 1, or 0 when it doesn't count
// (name unconfirmed)
H3_REPLACE_INT(8233E7B8, object_motion_time_stamp, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kMovesByAnimation = 0x200;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, object);
    // Without a physics body it can't be moved
    if (Load32(data + 160) == kNone)
        return 0;
    // One that only an animation moves: does that play now?
    if ((Load32(data + 172) & kMovesByAnimation) != 0)
    {
        const uint32_t animation = data + SignedShort(data + 336);
        if (animation == 0 || !True(Call(ctx, base, animation_state_keyframes_enabled, animation)) || (Load16(animation + 128) & 1) != 0
            || True(Call(ctx, base, animation_layers_move_on, animation)))
            return 0;
    }
    Store32(data + 168, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    Call(ctx, base, object_family_wake, object);
    return 1;
})

// Collects an object, all that is on it and all beside it in two lists.
//   In:  r3 lists {+4 one bit for each object, +260 objects, +8452 how many, +8456 their definitions, +16648 how many}; r4 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8220E208, object_tree_gather, {
    const uint32_t lists = ctx.r3.u32, first = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t object = first;
    do
    {
        const uint32_t data = Data(ctx, object), index = object & 0xFFFF;
        // Put the object into one list, and its definition into the other
        const uint32_t objects = Load32(lists + 8452);
        Store32(lists + 8452, objects + 1);
        Store32(lists + 260 + objects * 4, object);
        const uint32_t definitions = Load32(lists + 16648);
        Store32(lists + 16648, definitions + 1);
        Store32(lists + 8456 + definitions * 4, Load32(data));
        // And note that it is in: one bit for each object, 32 in each word
        const uint32_t word = lists + 4 + index / 32 * 4;
        Store32(word, Load32(word) | 1u << index % 32);
        // Then what is on it (this function calls itself), and what is beside it
        if (Load32(data + 8) != kNone)
            Call(ctx, base, object_tree_gather, lists, Load32(data + 8));
        object = Load32(data + 12);
    } while (object != kNone);
    return lists;
})

// Wakes all machines and controls on an object, and the object itself if it is one.
//   In:  r3 object
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82358CF8, object_tree_devices_wake, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kDeviceTypes = 0x190;  // one bit for each type: 4, 7 and 8 are machines, controls and the like
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, object);
    if ((ShiftBit(Signed8(Load8(data + 154))) & kDeviceTypes) != 0)
    {
        // What this flag tells the device isn't known
        Store32(data + 352, Load32(data + 352) | 4);
        Call(ctx, base, object_wake, object);
    }
    // The same for all that is on it
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
        Call(ctx, base, object_tree_devices_wake, child);
    return ctx.r3.u32;
})

// Tells a weapon what its owner wants: pull the trigger, reload, and so on.
//   In:  r3 weapon {+353 somebody holds it, +364 who, +374 what they want, +376 how far the trigger is pulled, +382 which part of the target,
//          +420 target, +540 its state, +620 when it had the target}; r4 what they want: one bit for each; f1 how far, 0 to 1
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D8248, weapon_set_input, {
    const uint32_t weapon = ctx.r3.u32, wishes = ctx.r4.u32;
    constexpr uint32_t kWakes = 0x19F, kLocksOn = 5, kIsCharged = 1, kLockedState = 6;
    constexpr uint32_t kByteScale = 0x82000A2C;  // 255.0
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data)), targetOut = frame.Address(8), partOut = frame.Address(0);
    // Is it somebody who plays, and not the computer?
    const auto IsPlayer = [&](uint32_t unit) { return unit != kNone && Load32(Data(ctx, unit) + 380) != kNone; };
    // From "0 to 1" to "0 to 255", so that it fits into a byte. The original leaves the number on the stack; so do we
    const int64_t pulled = ppc::Fctidz(Single(ctx.f1.f64 * Real(kByteScale)));
    Store64(targetOut, uint64_t(pulled));
    Store16(data + 374, wishes);
    Store8(data + 376, uint32_t(pulled));
    // What does its first trigger do? {+6}
    if (int32_t(Load32(definition + 1104)) > 0)
    {
        const uint32_t trigger = Load32(definition + 1108), kind = Load16(trigger + 6);
        // It has to lock on to a target first: is there one? Then note it, and when
        if (kind == kLocksOn && Load8(data + 540) != kLockedState && Load8(data + 353) != 0 && IsPlayer(Load32(data + 364))
            && True(Call(ctx, base, unit_get_trackable_target, Load32(data + 364), targetOut, partOut)))
        {
            Store32(data + 420, Load32(targetOut));
            Store8(data + 382, Load8(partOut));
            Store32(data + 620, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        }
        // It has to be charged: a player's weapon always stays awake then
        if (Load16(definition + 1032) == 1 && kind == kIsCharged && IsPlayer(Call(ctx, base, unit_get_controlling_unit, weapon)))
            Call(ctx, base, object_wake, weapon);
    }
    // While it sleeps it couldn't do what they want
    if ((wishes & kWakes) != 0)
        Call(ctx, base, object_wake, weapon);
    return ctx.r3.u32;
})
