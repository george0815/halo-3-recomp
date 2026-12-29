// The last part of a search for a way: turns what was found into the few next steps that an AI character walks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820CE208, path_straighten);
H3_GAME_FUNCTION(820CF148, path_avoid_obstacles);
H3_GAME_FUNCTION(82550A78, path_make_steps);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Makes the way for an AI character out of what a search has found: at most four steps, with rounded corners, going around things that stand there
// now.
//   In:  r3 the character, or -1; r4 the search {.., +12 start, .., +80 goal, .., +108 the piece of ground of the goal, +112 how far it was, +116
//        (bool) has searched, +120 from the last time, 28 bytes, .., +148 (short) the nearest piece, +152 how far that is from the goal, +160 where,
//        +176 (bool), ..}; r5 where to put the way {(bool) there is one, +1 (bool) up to the goal, +2, +4 where it starts, +20 where it ends, +52 how
//        far that is from the goal, +56 an obstacle, +60 (short) about that, +62 how many steps, +63 which one is next, +64 the steps, 28 bytes each,
//        +176 for the next time {(short) how often it has failed, +2 (short) how many doors, +4 the doors}}
//   Out: r3 (bool) there is a way
// (name unconfirmed)
H3_REPLACE_INT(820CD968, path_search_get_way, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActorSize = 2700, kStepSize = 28, kNodeSize = 68, kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kFailed = 176, kDoorCount = 178, kDoors = 180, kDoorSize = 8, kMostFails = 32;
    constexpr int32_t kMostSteps = 4, kMostDoors = 3;
    constexpr uint32_t kRoomForSteps = 40, kRoomForDoors = 10;
    const uint32_t actor = ctx.r3.u32, search = ctx.r4.u32, way = ctx.r5.u32;
    const uint32_t data = actor != kNone ? TlsElement(ctx, kActors, actor, kActorSize) : 0;
    GuestFrame frame(ctx, base, 1600);
    const uint32_t isWhole = frame.Address(32), finalCount = frame.Address(34), smoothCount = frame.Address(36), obstacleBits = frame.Address(40);
    const uint32_t doorCountAt = frame.Address(44), obstacleAt = frame.Address(48), doors = frame.Address(64);
    const uint32_t smooth = frame.Address(144), final = frame.Address(256), steps = frame.Address(368);
    const auto Seconds = [&](double seconds) {  // in steps of the game
        const double ticks = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(objects::TruncateToInt32(Single(ticks * seconds + Real(kHalf))));
    };
    const auto Finish = [&] {
        // How far from the goal does it end?
        Call(ctx, base, ai_point_distance_squared, way + 20, search + 80);
        StoreFloat(way + 52, Single(std::sqrt(ctx.f1.f64)));
        return uint32_t(Load8(way));
    };

    Store8(way, 0);
    Copy(way + kFailed, search + 120, 28);
    Store8(way + 2, 0);
    if (Load8(search + 116) == 0)
        return 0;

    // Where does it lead? To the goal, or if that wasn't reached to the nearest place, if this is nearer than now
    uint32_t last = Call(ctx, base, path_node_find, search, Load32(search + 108));
    if (int16_t(last) != -1)
    {
        Copy(way + 20, search + 80, 36);
        Store32(way + 52, Load32(kZero));
    }
    else if (Real(search + 152) < Real(search + 112))
    {
        last = Load16(search + 148);
        Copy(way + 20, search + 160, 16);
        Copy(way + 48, search + 188 + uint32_t(int32_t(int16_t(last))) * kNodeSize, 4);
        Copy(way + 36, kZeroVector, 12);
        Store32(way + 52, Load32(search + 152));
    }
    if (int16_t(last) == -1)
        return 0;

    // The steps from piece to piece, then the same without needless corners
    Store16(smoothCount, 0);
    Store16(finalCount, 0);
    Store16(doorCountAt, 0);
    Store32(frame.Address(4), doors);
    Store16(frame.Address(14), kRoomForDoors);
    Store8(isWhole, 1);
    const uint32_t count = Call(ctx, base, path_make_steps, actor, search, way, last, kRoomForSteps, steps, isWhole, doorCountAt);
    Call(ctx, base, path_straighten, search, count, steps, smoothCount, smooth, isWhole);

    uint32_t stepCount;
    bool isGood = true;
    if (data != 0 && (True(Call(ctx, base, record_object_is_creature, TlsElement(ctx, kActors, actor, kActorSize)))
        || Load8(data + 1620) != 0))
    {
        // Giants don't care about obstacles
        const int32_t most = Short(smoothCount) > kMostSteps ? kMostSteps : Short(smoothCount);
        stepCount = uint32_t(most);
        Call(ctx, base, memory_copy, final, smooth, uint32_t(most) * kStepSize);
    }
    else
    {
        // Around obstacles. When it has failed before, it tries now and then to get through them: over them, or by destroying them
        uint32_t mustGetThrough = Load8(search + 176);
        Store16(obstacleBits, 0);
        Store32(obstacleAt, kNone);
        if (const int32_t failed = Short(way + kFailed); mustGetThrough == 0 && failed > 0)
            mustGetThrough = failed / (1 << (Load16(way + kDoorCount) & 31)) % 2 == 1 ? 1 : 0;
        Store32(frame.Address(20), way + 2);
        Store32(frame.Address(4), obstacleAt);
        Store32(frame.Address(12), obstacleBits);
        isGood = True(Call(ctx, base, path_avoid_obstacles, actor, search, uint32_t(Load16(smoothCount)), smooth, mustGetThrough, finalCount,
            final, isWhole));
        stepCount = Load16(finalCount);
        if (isGood)
        {
            const uint32_t bits = Load16(obstacleBits), obstacle = Load32(obstacleAt);
            if ((bits & h3::native::obstacles::kFollows) != 0)
            {
                // It goes the same way: follow it for one second
                if (data != 0)
                {
                    Store32(data + 2128, obstacle);
                    Store16(data + 2132, Seconds(1));
                }
                Store32(way + 56, kNone);
                Store16(way + 60, 0);
            }
            else
            {
                Store32(way + 56, obstacle);
                Store16(way + 60, bits);
            }
            constexpr uint32_t kLookThere = 10, kUntil = 3;
            if (obstacle != kNone && actor != kNone && (bits & h3::native::obstacles::kDestroys) != 0)
                Call(ctx, base, actor_key_slot_set, actor, kLookThere, uint32_t(int32_t(int16_t(Seconds(Real(kFifth))))), kUntil);
        }
        else
        {
            Store32(way + 56, kNone);
            Store16(way + 60, 0);
        }
    }

    // Remember up to three doors on the way: the first, the last and the one in the middle
    if (Load16(way + kFailed) == 0)
    {
        const int32_t doorCount = Short(doorCountAt);
        const auto Remember = [&](uint32_t to, int32_t which) {
            Copy(way + kDoors + to * kDoorSize, doors + uint32_t(which) * kDoorSize, kDoorSize);
        };
        if (doorCount > 0)
            Remember(0, 0);
        if (doorCount > 1)
            Remember(1, doorCount - 1);
        if (doorCount > 2)
            Remember(2, doorCount / 2);
        Store16(way + kDoorCount, uint32_t(doorCount <= 0 ? 0 : doorCount >= kMostDoors ? kMostDoors : doorCount));
    }
    if (!isGood)
    {
        Store16(way + kFailed, Load16(way + kFailed) + 1);
        if (Short(way + kFailed) > int32_t(kMostFails))
            Store16(way + kFailed, 0);
        return Load8(way);
    }
    Store8(way, 1);
    Store8(way + 63, 0);
    Store8(way + 62, stepCount);
    Store8(way + 1, Load8(isWhole));
    Copy(way + 4, search + 12, 16);
    Call(ctx, base, memory_copy, way + 64, final, uint32_t(int32_t(int16_t(stepCount))) * kStepSize);
    if (Load8(way + 1) == 0)
        return Load8(way);
    // It ends where the last step ends; without any, where it starts
    if (const int32_t steppedTo = int8_t(Load8(way + 62)); steppedTo > 0)
    {
        const uint32_t lastStep = way + 64 + uint32_t(steppedTo - 1) * kStepSize;
        Copy(way + 20, lastStep + 12, 16);
        Copy(way + 48, lastStep + 4, 4);
    }
    else
    {
        Copy(way + 20, search + 12, 16);
        Copy(way + 48, search + 28, 4);
    }
    return Finish();
})
