// Values that go from one to another bit by bit: a shaking camera, effects on all sounds. And how far a door is open, and the
// bodies of an object's physics.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82081428, math_cosine);  // cosine (hooked)
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(822002E8, zone_set_portal_map_offset);
H3_GAME_FUNCTION(8225A2C8, object_find_seat_marker_pair);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kHalfTurn = 0x82024F00;  // pi, half a turn
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001

    // value held in [-most, most], as the originals' branches do it.
    // Not more than "most" up or down
    double Limit(double value, double most)
    {
        // Not below the lowest first, then not above the highest
        double limited = value > -most ? value : -most;
        return limited < most ? limited : most;
    }
}

// Lets something sway at random: it goes softly from one random place to the next.
//   In:  r3 state {+0 how many ticks the way takes, +2 how many have passed, +4 to, +16 from}; r7 1 = not up and down; r8 where to put the
//          place; f1 how far it goes at most; f2 and f3 least and most seconds for a way
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D36E0, shake_offset_update, {
    const uint32_t state = ctx.r3.u32, isFlat = ctx.r7.u32, out = ctx.r8.u32;
    const double farthest = ctx.f1.f64, least = ctx.f2.f64, most = ctx.f3.f64, zero = Real(kZero), half = Real(kHalf);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // One tick more
    Store16(state + 2, Load16(state + 2) + 1);
    if (int16_t(Load16(state + 2)) > int16_t(Load16(state)))
    {
        // It has arrived. The next way begins here and goes to a random place in the box from -farthest to +farthest
        const uint32_t seed = TlsSlot(ctx, tls::kRandomState);
        Copy(state + 16, state + 4, 12);
        const auto Between = [&](double from, double to) { return Single(NextRandomUnit(seed) * Single(to - from) + from); };
        StoreFloat(state + 4, Between(-farthest, farthest));
        StoreFloat(state + 8, Between(-farthest, farthest));
        StoreFloat(state + 12, True(isFlat) ? zero : Between(-farthest, farthest));
        // How long shall it take? The clock says how many ticks a second has {+4}; the half rounds to the nearest. At least one tick
        const double ticksPerSecond = Single(double(int16_t(Load16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
        const int32_t ticks = objects::TruncateToInt32(Single(Between(least, most) * ticksPerSecond + half));
        Store16(state + 2, 0);
        Store16(state, ticks < 1 ? 1 : ticks);
    }
    // How much of the way is left, 1 to 0? The cosine goes from 1 to -1 in half a turn, slowly at both ends: that makes it soft
    double left = zero;
    if (const int32_t ticks = int16_t(Load16(state)); ticks > 0)
    {
        const double passed = Single(double(int16_t(Load16(state + 2))));
        ctx.f1.f64 = Single(Single(passed / Single(double(ticks))) * Real(kHalfTurn));
        Call(ctx, base, math_cosine);
        left = Single(Single(ctx.f1.f64) * half + half);
    }
    const double gone = Single(Real(kOne) - left);
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        const double from = Real(state + 16 + axis);
        StoreFloat(out + axis, axis == 8 && True(isFlat) ? zero : Single(Single(Real(state + 4 + axis) - from) * gone + from));
    }
    return ctx.r3.u32;
})

// Lets up to two effects on all sounds come and go. Each goes bit by bit to where it should be; those that nobody wants any more
// fade out. (Probably filters: +12 and +16 begin as 0 and a full turn, which would be the lowest and the highest tone that is heard.)
//   In:  the state of the sounds {+492 the effects that are wanted now, +548 how many, +552 the two that are heard, +608 seconds since the
//          last time}. An effect has 28 bytes {+0 how fast, +4 how much of it is heard (0 to 1), +8 which one, or NONE, +12 and +16 two angles, +20
//          and +24 two numbers}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821A36B8, fading_values_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEffectBytes = 28;
    const uint32_t sounds = Load32(kSoundSystem), wantedList = sounds + 492, heardList = sounds + 552;
    const double seconds = Real(sounds + 608), silent = Real(kRealThousandth);
    // Goes nearer to a goal, but not farther than "most"
    const auto Approach = [](uint32_t number, double goal, double most) {
        StoreFloat(number, Single(Real(number) + Limit(Single(goal - Real(number)), most)));
    };

    // One bit for each of the two places that is still wanted
    uint32_t used = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(sounds + 548)); i++)
    {
        const uint32_t wanted = wantedList + i * kEffectBytes, name = Load32(wanted + 8);
        if (name == kNone)
            continue;
        // Is it heard already? Else take a place whose effect has faded out
        uint32_t place = kNone;
        for (uint32_t k = 0; k < 2; k++)
        {
            const uint32_t heard = heardList + k * kEffectBytes;
            if ((used >> k & 1) != 0)
                continue;
            if (Load32(heard + 8) == name)
            {
                place = k;
                break;
            }
            if (!(Real(heard + 4) > silent))
                place = k;
        }
        // Both places are used by others: it has to wait
        if (place == kNone)
            continue;
        const uint32_t heard = heardList + place * kEffectBytes;
        const double step = Single(seconds * Real(wanted));
        // The angles change by half a turn while the other numbers change by 1. If nothing can be heard yet, they jump
        const double turn = Single(step * Real(kHalfTurn));
        const bool isHeard = Real(heard + 4) > silent;
        for (const uint32_t angle : {12u, 16u})
        {
            if (isHeard)
                Approach(heard + angle, Real(wanted + angle), turn);
            else
                StoreFloat(heard + angle, Real(wanted + angle));
        }
        Approach(heard + 24, Real(wanted + 24), step);
        Approach(heard + 20, Real(wanted + 20), step);
        Approach(heard + 4, Real(kOne), step);
        StoreFloat(heard, Real(wanted));
        Store32(heard + 8, Load32(wanted + 8));
        used |= 1u << place;
    }
    // Those that nobody wants fade out
    for (uint32_t k = 0; k < 2; k++)
    {
        const uint32_t heard = heardList + k * kEffectBytes;
        if ((used >> k & 1) == 0)
            StoreFloat(heard + 4, Single(Real(heard + 4) + Limit(-Real(heard + 4), Single(Real(heard) * seconds))));
    }
    // The original leaves the bits on the stack; so do we
    Store32(ctx.r1.u32 - 48, used);
    return 1;
})

// Tells the rooms on both sides of a door or a machine how far it is open: for what can be seen, and for the sound that comes through.
//   In:  r3 object {+352 flags, +368 its group of switches or NONE, +372 how far it is open (0 to 1), +562 its first opening, +564 how many
//          openings, +566 in which part of the level, or NONE}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820EEE48, machine_door_update_portals, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kHasGroup = 0x100;  // it follows its group
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data)), group = Load32(data + 368);
    const double zero = Real(kZero), one = Real(kOne), position = Real(data + 372);
    // Does it have to be drawn through? Only if the group is switched on, or if it is at least a bit open
    const bool isGroupOn =
        group != kNone && (Load32(data + 352) & kHasGroup) != 0 && Real(TlsElement(ctx, tls::kDeviceGroups, group, 12) + 4) != zero;
    const bool isOpen = isGroupOn || (group != kNone && position != zero);
    // How much sound comes through? The definition has a number for closed {+412} and one for open {+408}
    const double closed = Real(definition + 412);
    const double loudness = ClampToUnit(Single(Single(Real(definition + 408) - closed) * position + closed));
    const uint32_t level = Load32(kScenario), zones = Load32(kZoneSet) * 36, activePortals = TlsSlot(ctx, tls::kActivePortals);
    // {+562 the first of its openings, +564 how many, +566 the room}
    for (int32_t i = Short(data + 562); i < Short(data + 562) + Short(data + 564); i++)
    {
        // In the level's definition is a list for each part of the level that is loaded now: which opening is the i-th of this object's?
        const uint32_t room = SignedShort(data + 566);
        const uint32_t part = Load32(level + 64) + Load32(Load32(level + 88) + zones + 4) * 44;
        const uint32_t opening = Load16(Load32(Load32(part + 36) + room * 24 + 16) + uint32_t(i) * 2);
        // The upper 6 bits say in which part of the level it is, the lower 10 bits which one it is there
        const int32_t name = int16_t(room << 10 | (opening & 0x3FF));
        const int32_t number = int32_t(uint32_t(name) << 22) >> 22, list = name >> 10;
        // One bit for each opening: 32 in a word, 16 words for each part of the level
        const uint32_t word = activePortals + uint32_t(list * 64) + uint32_t((number >> 5) * 4), bit = 1u << (number & 31);
        Store32(word, isOpen ? Load32(word) | bit : Load32(word) & ~bit);
        const uint32_t roomNow = SignedShort(data + 566);
        if (roomNow == kNone)
            continue;
        // Note the loudness for the sounds, as a whole number of 16 bits
        ctx.f1.f64 = loudness;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = one;
        const uint32_t packed = Call(ctx, base, real_quantize, 0u, uint32_t(i), data, 16u, 0u, 0u);
        const uint32_t place = Call(ctx, base, zone_set_portal_map_offset, roomNow, uint32_t(i));
        Store16(TlsSlot(ctx, tls::kGameSound) + (place + 28) * 2, packed);
    }
    return ctx.r3.u32;
})

// Lists for each bone of an object which bodies of its physics hang on it.
//   In:  r3 where to put it {+0 how many bones, +4 a list for each, +17412 a list of the bodies without a bone}. A list has 68 bytes: the
//          numbers of up to 64 bodies, one byte each, and how many {+64}; r4 object; r5 1 all bodies, 0 only those of the parts that the object has
//          now
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82259FD0, object_regions_by_node, {
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32, isAll = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kListBytes = 68, kBodyBytes = 176, kWithoutBone = 17412;
    Store32(out, 0);
    // From the object to its model, and from there to the model's physics
    const uint32_t model = Load32(TagData(Load32(Data(ctx, object))) + 64), physicsTag = model != kNone ? Load32(TagData(model) + 60) : kNone;
    if (physicsTag == kNone)
        return out;
    // {+88 how many bodies, +92 those, +312 how many bones}
    const uint32_t physics = TagData(physicsTag), bones = Load32(physics + 312);
    Store32(out, bones);
    // Empty all lists first
    for (uint32_t bone = 0; int32_t(bone) < int32_t(bones); bone++)
        Store32(out + 4 + bone * kListBytes + 64, 0);
    Store32(out + kWithoutBone + 64, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(physics + 88)); i++)
    {
        // A body {+0 its bone, +2 of which part of the object, +4 of which version of that part}
        const uint32_t body = Load32(physics + 92) + i * kBodyBytes, bone = SignedShort(body);
        const uint32_t list = bone == kNone ? out + kWithoutBone : out + 4 + bone * kListBytes;
        // Does the object have this part now? It could be broken off, or look different
        if (!True(isAll))
        {
            Call(ctx, base, object_find_seat_marker_pair, object, model, SignedShort(body + 2), SignedShort(body + 4), frame.Address(0),
                frame.Address(4));
            if (Load32(frame.Address(0)) == kNone || Load32(frame.Address(4)) == kNone)
                continue;
        }
        const uint32_t count = Load32(list + 64);
        Store8(list + count, i);
        Store32(list + 64, count + 1);
    }
    return out;
})
