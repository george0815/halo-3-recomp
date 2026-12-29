// Different small functions, about sounds, the AI, seats and controllers. What they have in common: they ask other
// functions, and write down the answer.
//
// Actors are the AI's soldiers (2700 bytes each); a prop reference is what an actor knows about somebody.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087890, texture_count_levels);
H3_GAME_FUNCTION(820AE250, object_get_scariness);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820F9390, sound_get_gain);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(821F7968, looping_sound_find);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(8233C698, object_region_is_destroyed);
H3_GAME_FUNCTION(8252FD48, actor_vehicle_range_get);
H3_GAME_FUNCTION(8253C398, actor_get_search_time_left);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealThreeHalves = 0x82026484;  // 1.5
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kPostureStays = 0x820239F0;  // in the table of postures, 20 bytes for each: a byte that is 1 for the injured and captured
}

// Works out how loud each of the four loudspeakers plays a sound.
//   In:  r3 sound; r4 its definition; r5 source {+4 (byte) which one of the sound's}; r6 where to write it {+0 bits, +44 four times decibels}
//   Out: r3 = 1, or 0 when the sound isn't there any more
// (name unconfirmed)
H3_REPLACE_INT(821F80E0, sound_channel_gains_set, {
    const uint32_t sound = ctx.r3.u32, definition = ctx.r4.u32, source = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kIsRunning = 0x6000, kHasLoudness = 16, kSourceBytes = 36;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // It has to be the same one still
    const uint32_t data = cseries::DatumTryAndGet(Load32(kLoopingSoundTable), sound);
    if (data == 0 || Load32(data + 8) != (Load32(data + 4) | kIsRunning))
        return 0;
    const uint32_t loudness = data + 168 + Signed8(Load8(source + 4)) * kSourceBytes, tag = TagData(definition);
    for (uint32_t i = 0; i < 4; ++i)
    {
        // From "0 to 1" to decibels
        ctx.f1.f64 = Real(loudness + i * 4);
        const uint32_t decibels = Call(ctx, base, gain_to_decibels);
        ctx.f1.f64 = Real(data + 20);
        // In decibels a sum makes a sound louder: add the sound's own volume
        Store32(frame.Address(0), Call(ctx, base, sound_get_gain, tag, decibels));
        Store32(frame.Address(4), Load32(data + 24));
        StoreFloat(out + 44 + i * 4, Single(Real(frame.Address(0)) + Real(frame.Address(4))));
    }
    Store32(out, Load32(out) | kHasLoudness);
    return 1;
})

// Moves the address of a texture that was loaded elsewhere. The address shares its word with other things.
//   In:  r3 texture {+32 address, +48 address of the smaller versions}; r4 and r5 how far
//   Out: r3 = how many sizes there are
// (name unconfirmed)
H3_REPLACE_INT(82087828, texture_addresses_move, {
    const uint32_t texture = ctx.r3.u32, moved = ctx.r4.u32, smallerMoved = ctx.r5.u32;
    // An address shares its word with other things: it has the upper 20 bits
    constexpr uint32_t kAddressBits = 0xFFFFF000;
    const auto Move = [&](uint32_t place, uint32_t bytes) {
        const uint32_t word = Load32(place);
        Store32(place, (((word & kAddressBits) + bytes) & kAddressBits) | (word & ~kAddressBits));
    };
    GuestFrame frame(ctx, base, 32);
    Move(texture + 32, moved);
    // Are there smaller versions?
    const uint32_t sizes = Call(ctx, base, texture_count_levels, texture);
    if (sizes > 1)
        Move(texture + 48, smallerMoved);
    return sizes;
})

// Notes which links between the parts of a thing still hold. A link holds as long as one of the pieces that carry it is whole, and one that needs no
// piece holds always.
//   In:  r3 the thing's part of the physics {.., +8 object}; r4 its model {.., +72 how it can break {.., +76 how many links, +80 the links, 28
//          bytes each {.., +8 how many pieces, +12 the pieces}}}; r5 where to write it: one bit for each link
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822575A8, object_links_note_intact, {
    const uint32_t body = ctx.r3.u32, model = ctx.r4.u32, holds = ctx.r5.u32;
    constexpr uint32_t kLinkBytes = 28, kPieceBytes = 36, kCarries = 1;
    GuestFrame frame(ctx, base, 96);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(model + 72) + 76)); ++i)
    {
        const uint32_t link = Load32(Load32(model + 72) + 80) + i * kLinkBytes, pieces = Load32(link + 8);
        // Take the bit away first, and set it again if anything still carries this link
        const uint32_t word = holds + i / 32 * 4, bit = objects::ShiftBit(i % 32);
        Store32(word, Load32(word) & ~bit);
        // One whole piece is enough
        bool isHeld = pieces == 0;
        for (uint32_t j = 0; int32_t(j) < int32_t(pieces) && !isHeld; ++j)
        {
            // {+0 which part of the object, +2 which version of it, +4 bits}
            const uint32_t piece = Load32(link + 12) + j * kPieceBytes;
            if ((Load32(piece + 4) & kCarries) != 0)
                isHeld = !True(Call(ctx, base, object_region_is_destroyed, Load32(body + 8), SignedShort(piece), SignedShort(piece + 2)));
        }
        if (isHeld)
            Store32(word, Load32(word) | bit);
    }
    return ctx.r3.u32;
})

// Whether an actor may do something new: it exists for at least 1.5 seconds, and its posture isn't one in which it stays as it is (injured,
// captured).
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8254FD10, actor_idle_long_enough, {
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), age = Load32(time + 12) - Load32(Actor(ctx, actor) + 68);
    // 1.5 seconds in ticks, to the nearest one. The original converts both numbers on its stack
    const uint32_t ticksPerSecond = SignedShort(time + 4);
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
    const uint32_t wait = ToWhole(Single(ToReal(ticksPerSecond) * Real(kRealThreeHalves) + Real(kHalf)));
    Store32(frame.Address(0), wait);
    if (int32_t(age) < int32_t(wait))
        return 0;
    const uint32_t posture = Call(ctx, base, actor_get_posture, actor);
    return int32_t(posture) <= 0 || Load8(kPostureStays + posture * 20) == 0 ? 1 : 0;
})

// Tells which object a character aims at, if a weapon can follow the part of it that it aims at ("tracking"). Not every part of a model can be
// followed; its file says which ones.
//   In:  r3 unit {.., +536 what it aims at, +540 which part, +544 how surely, 1 completely}; r4 where to put the object, or NONE; r5 where to put
//        which part
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82351028, unit_get_trackable_target, {
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, partOut = ctx.r5.u32;
    constexpr uint32_t kCanBeFollowed = 1, kPartBytes = 32;
    GuestFrame frame(ctx, base, 32);
    // Nothing, as long as nothing is found
    Store8(partOut, 0xFF);
    Store32(out, kNone);
    const uint32_t data = Data(ctx, unit), target = Load32(data + 536), part = Load32(data + 540);
    if (target == kNone || Real(data + 544) < Real(kOne))
        return 0;
    // Is it still there, and does it have a model?
    const uint32_t targetData = Call(ctx, base, object_try_and_get_2, target, kNone);
    if (targetData == 0 || int32_t(part) < 0)
        return 0;
    const uint32_t modelTag = Load32(TagData(Load32(targetData)) + 64);
    if (modelTag == kNone)
        return 0;
    // The model says for each part whether it can be followed {.., +148 how many parts, +152 the parts {.., +24 bits}}
    const uint32_t model = TagData(modelTag);
    if (int32_t(part) >= int32_t(Load32(model + 148)) || (Load32(Load32(model + 152) + part * kPartBytes + 24) & kCanBeFollowed) == 0)
        return 0;
    Store32(out, target);
    Store8(partOut, part);
    return 1;
})

// Whether two actors are within 4 units of each other, and the search of the other one ends in less than 4 seconds.
//   In:  r3 and r4 actors; r5 where to put how far apart they are, or 0; r6 where to put the time of the search in ticks (2 bytes), or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82542BB8, actors_near_and_search_ending, {
    const uint32_t actor = ctx.r3.u32, other = ctx.r4.u32, distanceOut = ctx.r5.u32, timeOut = ctx.r6.u32;
    constexpr uint32_t kNoEnd = 0x7FFF;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    // +856 where each of them is (x, y, z). The distance by Pythagoras
    const uint32_t from = Actor(ctx, actor) + 856, to = Actor(ctx, other) + 856;
    const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
    const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    const double four = Real(kRealFour);
    uint32_t time = kNoEnd;
    bool isBoth = false;
    if (distance < four)
    {
        // Only ask for the time when they are near. The original converts it on its stack
        time = Call(ctx, base, actor_get_search_time_left, other);
        const uint32_t ticks = Signed16(time);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticks))));
        const double secondsPerTick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
        isBoth = Single(secondsPerTick * ToReal(ticks)) < four;
    }
    if (distanceOut != 0)
        StoreFloat(distanceOut, distance);
    if (timeOut != 0)
        Store16(timeOut, time);
    return isBoth ? 1 : 0;
})

// Goes on to the next controller that belongs to a player.
//   In:  r3 cursor {player, controller}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821F7700, player_controller_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Look for the next one after the controller where the cursor is
    if (const uint32_t player = Load32(cursor); player != kNone)
        Store32(cursor + 4, Call(ctx, base, player_next_user_get, player, Load32(cursor + 4)));
    return Load32(cursor + 4) != kNone ? 1 : 0;
})

// Notes that a looping sound is used once more; it goes on until nobody uses it.
//   In:  r3 sound
//   Out: r3 = its entry, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F7A30, counted_sound_use_add, {
    const uint32_t sound = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The sound system says with three bytes whether it is ready
    const uint32_t system = Load32(kSoundSystem);
    const bool isReady = Load8(system + 152) != 0 && Load8(system + 153) != 0 && Load8(system + 154) != 0;
    const uint32_t entry = isReady && sound != kNone ? Call(ctx, base, looping_sound_find, sound) : kNone;
    if (entry != kNone)
    {
        // The lower two bits of the byte are something else, so one more use is 4
        const uint32_t uses = Element(Load32(kSoundImpulses), entry, 28) + 2;
        Store8(uses, Load8(uses) + 4);
    }
    return entry;
})

// Begins a charge with a vehicle: works out how close the actor has to come to its target before it rams it.
//   In:  r3 actor; r4 the behavior's state {.., +36 the distance}
//   Out: r3 = 1, or 0 without a target (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_INT(82530010, behavior_vehicle_charge_begin, {
    const uint32_t index = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kWaits = 3;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    // With some weapons a time runs down first
    const uint32_t actor = Actor(ctx, index), weapon = Call(ctx, base, actor_get_current_weapon_properties, index);
    if (weapon != 0 && Load16(weapon + 130) == kWaits && Short(actor + 2326) > 0)
        Store16(actor + 2326, Load16(actor + 2326) - 1);
    if (Load32(actor + 1196) == kNone)
        return 0;
    // The character's definition has numbers for each vehicle: {.., +156 the least distance, +160 the most}
    const uint32_t vehicle = Load32(Data(ctx, Load32(actor + 904))), properties = Call(ctx, base, actor_get_vehicle_properties, index, vehicle);
    Call(ctx, base, actor_vehicle_range_get, index);
    const double range = ctx.f1.f64, least = Real(properties + 156), span = Single(Real(properties + 160) - least), one = Real(kOne);
    // As far as its weapons reach, but not less than the least; and the span is at least 1
    StoreFloat(state + 36, Single((span < one ? one : span) + (least > range ? least : range)));
    return 1;
})

// Gives how much more frightening somebody is than the actor itself.
//   In:  r3 actor; r4 prop reference: who {.., +12 prop, +16 object}; r5 state {.., +36 their actor, or NONE}; r6 where to put it {.., +68}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825641C8, actor_target_fright_difference, {
    const uint32_t index = ctx.r3.u32, reference = ctx.r4.u32, state = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    double more = zero;
    // Only an enemy who is still a danger counts
    if (Load8(TlsElement(ctx, tls::kProps, Load32(reference + 12), 196) + 43) != 0
        && Load8(Call(ctx, base, prop_reference_position, reference) + 100) == 0)
    {
        // An actor knows how frightening it is (+1000); for others work it out
        if (const uint32_t other = Load32(state + 36); other != kNone)
            ctx.f1.f64 = Real(Actor(ctx, other) + 1000);
        else
            Call(ctx, base, object_get_scariness, Load32(reference + 16));
        const double difference = Single(ctx.f1.f64 - Real(Actor(ctx, index) + 1000));
        more = difference < zero ? zero : difference;
    }
    StoreFloat(out + 68, more);
    return ctx.r3.u32;
})
