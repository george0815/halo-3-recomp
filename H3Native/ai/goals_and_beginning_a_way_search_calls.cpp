// AI characters go somewhere: which jumps their friends take, where exactly the goal is, and beginning a search for a way.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8254EBD8, script_order_find_place);
H3_GAME_FUNCTION(8256A038, pathfinding_hint_reference_valid);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    using namespace h3::native::cseries::vectors;

    constexpr uint32_t kActorSize = 2700;
}

// Finds which marked places of the level (jumps, climbs) the others of an AI character's group are about to use, so that it can go another way: up to
// four, those first that most of the others use while they are nearer to them.
//   In:  r3 the character {.., +108 its group or -1, .., +856 place, ..}; r4 where to put them, 18 bytes: {(short) which place, (short) in which part
//        of the level} four times, +16 (short) how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820CCBF8, group_find_used_hints, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kGroupSize = 264, kPath = 1836, kStepSize = 28, kMarkedPlace = 5, kGoesFirst = 0x82518650;
    constexpr uint32_t kNearer = 0x8203385C;  // 0.2
    constexpr int32_t kMost = 25, kMostWanted = 4;
    const uint32_t out = ctx.r4.u32, data = TlsElement(ctx, kActors, ctx.r3.u32, kActorSize);
    for (uint32_t i = 0; i < 18; i += 2)
        Store16(out + i, 0);
    const uint32_t group = Load32(data + 108);
    if (group == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t list = frame.Address(0);  // {(short) which place, (byte) part of the level, (byte) how often}
    const auto Votes = [&](int32_t index) { return list + uint32_t(index) * 4 + 3; };
    int32_t count = 0;
    uint32_t next = Load32(TlsElement(ctx, tls::kClumps, group, kGroupSize) + 32);
    while (next != kNone)
    {
        const uint32_t other = TlsElement(ctx, kActors, next, kActorSize), path = other + kPath;
        next = Load32(other + 112);
        if (Load8(path) == 0 || Load16(other + 1828) != 1)
            continue;  // it doesn't go anywhere
        for (int32_t i = 0; i < int8_t(Load8(path + 62)); ++i)
        {
            const uint32_t step = path + 64 + uint32_t(i) * kStepSize, hint = step + 8;  // {(short) part of the level, (short) which place}
            if (Load16(step) != kMarkedPlace || !True(Call(ctx, base, pathfinding_hint_reference_valid, hint)))
                continue;
            // Is it on the list already? The original wants to test that, but always looks at the 4 bytes before the list, so mostly it isn't found
            int32_t index = -1;
            const uint32_t beforeList = list - 4;
            if (count > 0)
            {
                ctx.r3.u64 = uint64_t(count);  // the leftover: how many were compared, or the part of the level
                const int32_t part = int8_t(Load8(beforeList + 2));
                if (Load16(beforeList) == Load16(hint + 2) && part == Short(hint))
                {
                    index = 0;
                    ctx.r3.u64 = uint64_t(int64_t(part));
                }
            }
            if (index == -1 && count < kMost)
            {
                index = count++;
                const uint32_t entry = list + uint32_t(index) * 4;
                Store16(entry, Load16(hint + 2));
                Store8(entry + 3, 0);
                Store8(entry + 2, Load16(hint));
                ctx.r3.u64 = list + 3;
            }
            if (index == -1)
                continue;
            if (other == data)
            {
                Store8(Votes(index), Load8(Votes(index)) - 1);
                continue;
            }
            // It counts if the other one is nearer to it
            const uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(hint)));
            const uint32_t marked = Load32(map + 76) + uint32_t(int32_t(Short(hint + 2))) * 20;
            const uint32_t pointsOf = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(hint)));
            const Vector point = ReadVector(Load32(pointsOf + 52) + (Load32(marked + 8) & 0xFFFF) * 12);
            const Vector theirs = ReadVector(other + 856), own = ReadVector(data + 856);
            const double x = Single(theirs.x - point.x), y = Single(theirs.y - point.y), z = Single(theirs.z - point.z);
            const double ownX = Single(own.x - point.x), ownY = Single(own.y - point.y), ownZ = Single(own.z - point.z);
            const double theirDistance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
            const double ownDistance = Single(std::sqrt(Single(ownY * ownY + Single(ownZ * ownZ + Single(ownX * ownX)))));
            if (ownDistance > Single(theirDistance - Real(kNearer)))
                Store8(Votes(index), Load8(Votes(index)) + 1);
        }
    }
    if (count > kMostWanted)
    {
        Call(ctx, base, sort_values, list, uint32_t(count), kGoesFirst, 0u);
        count = kMostWanted;
    }
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = list + uint32_t(i) * 4;
        if (Load8(entry + 3) == 0)
            continue;
        Store16(out + uint32_t(i) * 4, Load16(entry));
        Store16(out + uint32_t(i) * 4 + 2, Load16(entry + 2));
        Store16(out + 16, Load16(out + 16) + 1);
    }
    return ctx.r3.u32;
})

// Works out where exactly an AI character has to go for what it wants: to a point, to a place to fight from, or to somebody.
//   In:  r3 the wish {(short) 1 near a point, 2 exactly to a point, 3 to a firing position, 4 to somebody, +2 (short) bits, +4 the point {place, +12
//        what it moves with, +16 on which ground}, or which position or whom, .., +40 how near is enough, .., +56 something to go around or 0, ..};
//        r4 the character; r5 where to put the goal {place, +12 what it moves with, +16 a direction, +28 on which ground, +32 how near is enough}; r6
//        where to put 1 if it goes straight there without looking for a way, or 0
//   Out: r3 (bool) it can go there
// (name unconfirmed)
H3_REPLACE_INT(820CCF60, actor_wish_get_goal, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t
    {
        kNearPoint = 1,
        kToPoint = 2,
        kToPosition = 3,
        kToSomebody = 4
    };
    constexpr uint32_t kPropSize = 60, kGround = 28, kNearness = 32, kDirection = 16;
    const uint32_t wish = ctx.r3.u32, actor = ctx.r4.u32, goal = ctx.r5.u32, straightAt = ctx.r6.u32;
    const uint32_t data = TlsElement(ctx, kActors, actor, kActorSize), kind = Load32(data + 92);
    GuestFrame frame(ctx, base, 128);
    const uint32_t otherGround = frame.Address(0), place = frame.Address(16), otherPlace = frame.Address(32), otherDirection = place;
    bool isPossible = true, goesStraight = Load8(data + 825) != 0;

    // Some that fly now and then go straight too, while they fly
    const uint32_t body = Data(ctx, Load32(data + 20));
    if (Load32(body + uint32_t(Short(body + 358))) == 5)
    {
        const uint32_t general = Call(ctx, base, character_get_general_properties, kind),
            movement = Call(ctx, base, character_get_movement_properties, kind);
        if (general != 0 && (Load32(general) & 2) == 0 && movement != 0 && (Load32(movement) & 0x200) != 0)
            goesStraight = true;
    }
    // A goal is a place, its ground, no direction, and how near is enough
    const auto SetGoal = [&](uint32_t from, uint32_t ground, uint32_t nearness) {
        Copy(goal, from, 16);
        Store32(goal + kGround, ground);
        Copy(goal + kDirection, kZeroVector, 12);
        Store32(goal + kNearness, nearness);
    };
    switch (Load16(wish))
    {
    case kNearPoint:
        // Near a point: the wish says how near
        SetGoal(wish + 4, Load32(wish + 20), Load32(wish + 40));
        break;
    // Exactly to a point, and straight there
    case kToPoint:
        goesStraight = true;
        SetGoal(wish + 4, Load32(wish + 20), Load32(kZero));
        break;
    // A firing position. Those in the air and at walls are only for characters that can fly or climb
    case kToPosition:
    {
        const uint32_t position = Call(ctx, base, firing_position_get, Load32(wish + 4));
        if (position == 0)
        {
            isPossible = false;
            break;
        }
        const uint32_t movement = Call(ctx, base, character_get_movement_properties, kind), bits = Load16(wish + 2);
        uint32_t ground = Load32(position + 24);
        const auto MayFly = [&] { return (Load32(movement) & 0x200) != 0; };
        if (movement != 0 && (bits & 0x40) != 0)
        {
            ground = kNone;  // in the air
            goesStraight = goesStraight || MayFly();
        }
        else if (movement != 0 && (bits & 0x20) != 0)
        {
            // At a wall: only for those that can climb
            isPossible = (Load32(movement) & (0x40 | 0x80)) != 0;
            goesStraight = goesStraight || (isPossible && MayFly());
        }
        Store32(otherGround, ground);  // (counts below if the place beside something has none of its own)
        if (isPossible)
            SetGoal(position, ground, Load32(kZero));
        break;
    }
    // Where that one was seen last, or a place from which one gets to them
    case kToSomebody:
    {
        const uint32_t target = Load32(wish + 4), known = Call(ctx, base, prop_reference_position,
            TlsElement(ctx, kProps, target, kPropSize));
        Call(ctx, base, target_find_way_place, actor, target);
        // Straight: the place itself. Otherwise the place on the ground from which one gets to them
        if (goesStraight)
        {
            Copy(place, known + 16, 12);
            Store32(place + 12, kNone);
        }
        else
            Copy(place, known + 76, 16);
        SetGoal(place, Load32(known + 72), Load32(wish + 40));
        break;
    }
    default:
        break;
    }

    // Perhaps it has to stand beside something instead
    if (Load32(wish + 56) != 0
        && True(Call(ctx, base, script_order_find_place, wish + 56, actor, goal, goal + kGround, otherPlace, otherDirection, otherGround)))
    {
        Store32(goal + kGround, Load32(otherGround));
        Copy(goal + kDirection, otherDirection, 12);
        Copy(goal, otherPlace, 16);
    }
    // Exactly to a place needs known ground there
    if (isPossible && !goesStraight && Real(goal + kNearness) == Real(kZero)
        && !True(Call(ctx, base, pathfinding_sector_reference_valid, goal + kGround))) isPossible = false;
    // Tell the caller whether it goes straight
    if (straightAt != 0)
        Store32(straightAt, goesStraight ? 1 : 0);
    return isPossible ? 1 : 0;
})

// Gets everything ready for a search for a way.
//   In:  r3 what the one who goes can do, 76 bytes; r4 the search, 164 KB; r5 what else it must keep to, 28 bytes, or 0; r7 what to stay away from,
//        28 bytes, or 0; r8 which marked places others use already, 18 bytes (see group_find_used_hints, 820CCBF8), or 0
//   Out: r3 = the search
// (name unconfirmed)
H3_REPLACE_INT(820CD5F0, path_search_prepare, {
    constexpr uint32_t kAbilitiesSize = 76, kLimits = 120, kLimitsSize = 28, kPieces = 0x220B4;
    constexpr uint32_t kAvoid = 0x280BC, kAvoidSize = 28, kUsedHints = 0x280D8, kUsedHintsSize = 18, kLast = 0x281DA;
    const uint32_t abilities = ctx.r3.u32, search = ctx.r4.u32, limits = ctx.r5.u32, avoid = ctx.r7.u32, usedHints = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    // Copies a part, or empties it when nothing is given
    const auto SetPart = [&](uint32_t part, uint32_t from, uint32_t bytes) {
        for (uint32_t i = 0; i < bytes; i += 2)
            Store16(search + part + i, from != 0 ? Load16(from + i) : 0);
    };
    // Nothing is found yet, and no step is taken
    Store8(search + 116, 0);
    Store16(search + 148, 0xFFFF);
    Store16(search + 178, 0);
    Store16(search + kPieces, 0);
    SetPart(kLimits, limits, kLimitsSize);
    Call(ctx, base, memory_copy, search, abilities, kAbilitiesSize);
    Store32(search + 76, 0);
    Store8(search + 176, 0);
    SetPart(kAvoid, avoid, kAvoidSize);
    SetPart(kUsedHints, usedHints, kUsedHintsSize);
    Store16(search + kLast, 0);
    return ctx.r3.u32;
})
