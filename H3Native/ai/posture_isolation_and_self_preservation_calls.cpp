// AI characters put their weapon away or take it out, go berserk, look for a way out when no way leads to them, and save themselves. Also gives back
// shared memory.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_objects.h"
#include "types/way_links.h"

#include <cstdint>

H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820BF180, actor_should_lower_weapon);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250B318, ground_is_broken);
H3_GAME_FUNCTION(825174E0, actor_jump_to_point);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(8254EFA0, actor_obey_order);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace ground_flags = h3::native::ground_flags;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    using namespace h3::native::cseries::vectors;

    constexpr uint32_t kActorSize = 2700;
}

// Brings an AI character's body into the state that its thoughts want: berserk or not, its weapon put away or in its hand. Then lets it do
// its next small action, if it has one.
//   In:  r3 actor: the character: {.., +20 its body, .., +828 (byte) its weapon is put away, .., +834 (byte) is berserk, .., +836 and
//          +837 (bytes) what it wants of these two, .., +940 forward, .., +1196 its enemy, .., +1672 the small action {kind or 0, ..}}
//   Out: r3 = 1 if it is busy with that (1 byte)
// (name unconfirmed)
H3_REPLACE_INT(820C7428, actor_update_berserk_and_weapon, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMessageSize = 52;
    constexpr uint32_t kForwardX = 0x8203AACC, kNearlySame = 0x820265BC;           // {1, 0, 0}; 0.9
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize), unit = Load32(data + 20);
    GuestFrame frame(ctx, base, 336);
    const uint32_t target = frame.Address(0), way = frame.Address(24), message = frame.Address(48), other = frame.Address(112);
    const uint32_t speech = frame.Address(176);
    const auto IsOnFoot = [&](uint32_t body) {
        const uint32_t bodyData = Data(ctx, body);
        return Load32(bodyData + uint32_t(Short(bodyData + 358))) == 0;
    };
    const auto Ask = [&](uint32_t at, uint32_t what, bool choice) {
        for (uint32_t i = 0; i < kMessageSize; i += 4)
            Store32(at + i, 0);
        Store32(at, what);
        Store8(at + 4, choice ? 1 : 0);
        return True(Call(ctx, base, object_submit_action, Load32(data + 20), at));
    };
    // It has a weapon in its hand, or the gun of its vehicle: so nothing is put away
    if (unit != kNone && Call(ctx, base, actor_get_current_weapon, actor) != kNone)
        Store8(data + 828, 0);

    // Berserk or not
    bool isBusy = false;
    if (unit != kNone && IsOnFoot(unit) && Load8(data + 834) != Load8(data + 836))
    {
        if (Load8(data + 836) != 0)
        {
            const bool hasNone = Call(ctx, base, unit_get_first_other_weapon, Load32(data + 20)) == kNone
                && True(Call(ctx, base, actor_has_weapon_that_shoots, actor));
            if (Ask(message, h3::native::actions::kBerserk, hasNone))
            {
                constexpr uint32_t kSpoken = h3::native::cries::kBerserk, kImportance = 13;
                // It roars, and the others may say something about it
                if (const uint32_t body = Load32(data + 20); body != kNone)
                    Call(ctx, base, unit_speak, body, kSpoken, kNone, kImportance, 0u, 0u);
                Call(ctx, base, speech_event_begin, speech, h3::native::speech::kSomebodyIsBerserk, Load32(data + 20), kNone, kNone, kNone, 0u);
                Call(ctx, base, ai_dialogue_say_fitting, speech);
            }
            isBusy = true;
        }
        Store8(data + 834, Load8(data + 836));
    }
    const uint32_t body = Load32(data + 20);
    if (True(Call(ctx, base, unit_has_active_stimulus, body)))
        return isBusy ? 1 : 0;  // it is still moving because of something else
    if (isBusy)
        return 1;

    // The weapon away or in the hand
    if (Load8(data + 828) != Load8(data + 837))
    {
        if (Load8(data + 837) != 0)
        {
            Call(ctx, base, unit_begin_plain_task, body, h3::native::actions::kStow);
            Store8(data + 828, 1);
            return 1;
        }
        // Before it takes the weapon out, it turns to where it will look then: straight along its way
        for (uint32_t i = 0; i < 20; i += 4)
            Store32(target + i, 0);
        bool looksThere = true;
        if (Load32(data + 1196) != kNone && Load32(data + 2692) == kNone && Load32(data + 904) == kNone)
        {
            constexpr uint32_t kDirection = 2, kForMovingBody = 1;
            Store16(target + 16, 0xFFFF);
            Store16(target + 18, 0xFFFF);
            Copy(target + 4, kForwardX, 12);
            Store32(target, kDirection);
            if (True(Call(ctx, base, actor_get_direction_to_goal, target, actor, kForMovingBody, 0u, way, 0u, 0u)))
            {
                const double sideAndUp = Single(Real(data + 944) * Real(way + 4) + Single(Real(data + 948) * Real(way + 8)));
                looksThere = Single(Real(data + 940) * Real(way) + sideAndUp) > Real(kNearlySame);
            }
        }
        if (looksThere)
        {
            const bool holdsWeaponUp = !True(Call(ctx, base, actor_should_lower_weapon, actor));
            if (Ask(other, h3::native::actions::kDraw, holdsWeaponUp))
                Store8(data + 828, 0);
        }
        else if (Load32(target) != kNone)
        {
            Store32(data + 1720, Load32(data + 1720) | 2);
            Store16(data + 1512, 4);
            Copy(data + 1516, target, 20);
            Store8(data + 1567, 1);
        }
        return 1;
    }

    // The small action. When it is over, forget it
    const uint32_t action = data + 1672;
    if (!IsOnFoot(Load32(data + 20)) || Load32(action) == 0 || Call(ctx, base, actor_obey_order, action, actor) == 0)
        return 0;
    Store32(action, 0);
    Store8(action + 4, 0);
    Store8(action + 5, 0);
    Store16(action + 6, 0);
    Store32(action + 8, 0);
    Copy(action + 12, kZeroVector, 12);
    Store16(action + 24, 0xFFFF);
    Store16(action + 26, 0xFFFF);
    Store32(action + 28, kNone);
    Copy(action + 32, kForwardX, 12);
    Store16(action + 44, 0xFFFF);
    Store16(action + 46, 0xFFFF);
    return 0;
})

// An AI character stands somewhere from where no way leads on. Tests eight points around it, each 2 away, and goes straight to the first on which it
// could walk and which belongs to another piece of ground.
//   In:  r3 the character {.., +20 its body, .., +856 place, .., +898 (bool) climbs, .., +940 forward}; r4 the search for a way that has failed:
//        pieces of ground that it knows already don't help; or 0
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820C84E0, actor_leave_isolated_ground, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDiagonal = 0x8202974C, kMinusDiagonal = 0x82000930, kMinusOne = 0x82032938;  // 0.7071, -0.7071, -1
    constexpr uint32_t kUpward = 0x8203AAE4, kHowFar = 0x820242D8, kHowHigh = 0x82026484;             // {0, 0, 1}, 2, 1.5
    constexpr uint32_t kPoints = 8, kVectorSize = 12, kClimbs = 898;
    const uint32_t actor = ctx.r3.u32, search = ctx.r4.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 352);
    const uint32_t point = frame.Address(16), piece = frame.Address(32), ways = frame.Address(48), hit = frame.Address(144);

    // Which way is up? For one that crawls on walls it is its own
    const uint32_t bodyData = Data(ctx, Load32(data + 20)), move = Load32(bodyData + uint32_t(Short(bodyData + 358)));
    const uint32_t upAt = move == 7 || move == 8 ? bodyData + 108 : kUpward;
    const Vector up = ReadVector(upAt), forward = ReadVector(data + 940), place = ReadVector(data + 856);
    const Vector left = {Single(up.y * forward.z - Single(up.z * forward.y)), Single(up.z * forward.x - Single(up.x * forward.z)),
                         Single(up.x * forward.y - Single(up.y * forward.x))};
    const auto Times = [](const Vector& vector, uint32_t factor) {
        const double by = Real(factor);
        return Vector{Single(vector.x * by), Single(vector.y * by), Single(vector.z * by)};
    };
    const auto Plus = [](const Vector& a, const Vector& b) { return Vector{Single(a.x + b.x), Single(a.y + b.y), Single(a.z + b.z)}; };
    const auto Minus = [](const Vector& a, const Vector& b) { return Vector{Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; };
    // The eight directions: ahead, half to the left and half to the right first, straight back last
    const Vector partLeft = Times(left, kDiagonal), partForward = Times(forward, kDiagonal), partBack = Times(forward, kMinusDiagonal);
    const Vector directions[kPoints] = {forward, Plus(partLeft, partForward), Minus(partForward, partLeft), left, Times(left, kMinusOne),
                                        Plus(partLeft, partBack), Minus(partBack, partLeft), Times(forward, kMinusOne)};
    for (uint32_t i = 0; i < kPoints; ++i)
        WriteVector(ways + i * kVectorSize, directions[i]);

    const double far = Real(kHowFar), high = Real(kHowHigh);
    for (const Vector& way : directions)
    {
        Store16(hit + 32, 0xFFFF);
        const auto At = [&](double from, double along, double upward) { return Single(upward * high + Single(along * far + from)); };
        // Which piece of ground is below the point 2 away in this direction? It is looked for from a little above
        WriteVector(point, {At(place.x, way.x, up.x), At(place.y, way.y, up.y), At(place.z, way.z, up.z)});
        ctx.f1.f64 = Real(kZero);
        const uint32_t ground = Call(ctx, base, ground_find_along, point, upAt, 0u, hit);  // {(short) part of the level, (short) piece}
        Store32(piece, ground);
        if (!True(Call(ctx, base, pathfinding_sector_reference_valid, piece)))
            continue;
        // The failed search has been there already: that doesn't lead on either
        if (search != 0 && int16_t(Call(ctx, base, path_node_find, search, ground)) != -1)
            continue;
        const uint32_t part = ground >> 16, map = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
        const uint32_t pieceData = Load32(map + 4) + uint32_t(int32_t(int16_t(ground))) * 8, bits = Load16(pieceData);
        // One that climbs on walls may also go where the level's makers have drawn a way for it
        if ((bits & ground_flags::kWalkable) == 0 && (Load8(data + kClimbs) == 0 || (bits & ground_flags::kUser) == 0))
            continue;
        if ((bits & ground_flags::kBreakable) != 0 && True(Call(ctx, base, ground_is_broken, part, map, pieceData)))
            continue;
        if (True(Call(ctx, base, actor_jump_to_point, actor, point, 0u)))
            return 1;
    }
    return 1;
})

// What does an AI character that saves itself do for that? Hands the reasons on to the behavior that it chooses.
//   In:  r3 actor: the character: {.., +834 (byte) is berserk}
//        r4 level: the behavior's level (2 bytes)
//        r5 choice: what the chosen one gets to begin with: {.., +12 the reasons}
//   Out: r3 = the behavior that it shall contain; 2 none, -1 it is over (2 bytes)
// (name from the game's own list of behaviors: "self_preservation")
H3_REPLACE_INT(820CAC88, behavior_self_preservation_decide, {
    constexpr uint32_t kReasons = 12, kReasonsSize = 24;
    const uint32_t actor = ctx.r3.u32, level = ctx.r4.u32, choice = ctx.r5.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    // Somebody who is berserk doesn't think of that
    if (Load8(data + 834) != 0)
        return kNone;
    const int32_t depth = int16_t(level);
    const uint32_t state = depth >= 0 && depth < 8 ? data + uint32_t(Short(data + 628 + uint32_t(depth) * 2)) + 116 : 0;
    GuestFrame frame(ctx, base, 16);
    Copy(choice + kReasons, state + kReasons, kReasonsSize);
    // Is there something that it can do?
    const uint32_t child = Call(ctx, base, actor_behavior_choose_child, actor, level, choice);
    if (int16_t(child) != -1)
        return child;
    Store8(state + 37, 1);  // there is nothing that it could do
    return 2;
})

// Gives back the memory that the physics library uses while it works, if there is any.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820CC4B8, physics_work_memory_release, {
    constexpr uint32_t kMemorySize = 0x82DEEA88;
    const uint32_t memory = Load32(kPhysicsStoreThird);
    if (memory == 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    CallMethod(ctx, base, memory, 0, 0u);
    Store32(kMemorySize, 0);
    Store32(kPhysicsStoreThird, 0);
    return ctx.r3.u32;
})
