// Straightens the way that a search has found: an AI character shall not walk from the middle of one piece of ground to the middle of the next.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(8211D918, points_test_line);
H3_GAME_FUNCTION(8211EFD8, path_find_corner_of_obstacle);
H3_GAME_FUNCTION(8211F8D0, circle_tangent_pair_point);
H3_GAME_FUNCTION(8250B200, ai_direction_from_flags);
H3_GAME_FUNCTION(82575AB0, path_choose_side);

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

    constexpr uint32_t kStepSize = 28, kPlace = 12, kFrame = 24;
    constexpr uint32_t kNoEdge = 0xFFFF;

    constexpr uint32_t kWallsNorthSouth = ground_flags::kWallNorth | ground_flags::kWallSouth;
    constexpr uint32_t kWallsEastWest = ground_flags::kWallEast | ground_flags::kWallWest;

    // Copies three coordinates in another order, so that "up" is the last of them; `order` is a row {(short), (short), (short)} of a table
    void Reorder(uint32_t to, uint32_t from, uint32_t order)
    {
        for (uint32_t i = 0; i < 3; ++i)
            Store32(to + i * 4, Load32(from + uint32_t(int32_t(Short(order + i * 2))) * 4));
    }
}

// Straightens a way: leaves out all steps that aren't needed because the character can walk straight past them, and lays the way around corners so
// that the character doesn't touch them. Stops after four steps, or when it is far enough for now.
//   In:  r3 the search {the character's width, .., +12 where it starts, .., +69 (byte), .., +73 (bool) also far ones, .., +120 blocked edges}; r4
//        (short) how many steps; r5 the steps, 28 bytes each {(short) how it goes on, 0xFFFF: it walks, +2 (short) bits, +4 the piece of ground
//        {(short) part of the level, (short) which}, +8 what for a jump, +12 where, +24 (short) what that moves with, +26}; r6 where to put how many
//        are left (short); r7 where to put them; r8 where to put 0 if the way doesn't come to its end any more (byte)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820CE208, path_straighten, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFlatFirst = 0x8203AB30, kFlatBack = 0x8203AB54, kOrderSize = 6;  // tables for Reorder: there and back
    constexpr uint32_t kUpward = 0x8203AAE4, kFarEnough = 0x82000958;  // {0, 0, 1}; 400 = 20 times itself
    constexpr int32_t kMostSteps = 4;
    const uint32_t search = ctx.r3.u32, steps = ctx.r5.u32, countAt = ctx.r6.u32, out = ctx.r7.u32, isWholeAt = ctx.r8.u32;
    const int32_t stepCount = int16_t(ctx.r4.u32);
    if (stepCount <= 1)
    {
        Store16(countAt, 1);
        Copy(out, steps, kStepSize);
        return search;
    }
    GuestFrame frame(ctx, base, 576);
    const uint32_t groundAt = frame.Address(72), place = frame.Address(80), up = frame.Address(112), corner = frame.Address(144);
    const uint32_t flatPlace = frame.Address(160), flatMiddle = frame.Address(176), flatNext = frame.Address(200), flatOther = frame.Address(216);
    const uint32_t flatFirst = frame.Address(232), flatBefore = frame.Address(248), flatCorner = frame.Address(264), way = frame.Address(280);
    const uint32_t obstacle = frame.Address(304), secondObstacle = frame.Address(352);
    const uint32_t blockedEdges = search + 120;
    const double width = Real(search), zero = Real(kZero), one = Real(kOne);

    const auto IsGround = [&](uint32_t ground) { return True(Call(ctx, base, pathfinding_sector_reference_valid, ground)); };
    const auto BitsOf = [&](uint32_t ground) {
        const uint32_t part = Load16(ground), which = uint32_t(int32_t(Short(ground + 2)));
        return Load16(Load32(Call(ctx, base, structure_bsp_get_pathfinding_data, part) + 4) + which * 8);
    };
    const auto StepAt = [&](int32_t index) { return steps + uint32_t(index) * kStepSize; };
    const auto IsWalked = [&](uint32_t step) { return Load16(step) == 0xFFFF && IsGround(step + 4); };

    // Where the straightened way has come to: a place, on which ground, and what that moves with
    Copy(place, search + 12, 12);
    uint32_t movesWith = Load16(search + 24);
    Store32(groundAt, Load32(steps + 4));
    int32_t count = 0;
    bool isWhole = false;
    for (int32_t index = 0; index < stepCount;)
    {
        const uint32_t step = StepAt(index);
        uint32_t edge = kNoEdge, edgePart = kNone;     // what is in the way
        uint32_t jumpKind = 0xFFFF, jumpFor = kNone;  // for a step that isn't walked
        int32_t turn = -1;                             // the first step that can't be reached in a straight line

        // Which of the three axes is up here, and does it point there or the other way?
        uint32_t axis = 2, isPositive = 1;
        const bool isOnGround = IsGround(groundAt);
        uint32_t groundBits = 0;
        if (isOnGround)
        {
            groundBits = BitsOf(groundAt);
            if ((groundBits & ground_flags::kStep) != 0)
                Copy(up, kUpward, 12);
            else
                Call(ctx, base, ai_direction_from_flags, uint32_t(int32_t(int16_t(groundBits))), up);
            Call(ctx, base, reference_frame_vector_to_world, movesWith, up, up);
            const double x = std::fabs(Real(up)), y = std::fabs(Real(up + 4)), z = std::fabs(Real(up + 8));
            if (z < y || z < x)
                axis = y < x ? 0 : 1;
            isPositive = Real(up + axis * 4) > zero ? 1 : 0;
        }
        const bool isWalked = IsWalked(step);
        if (isWalked && isOnGround)
        {
            // Stairs and a floor count as the same. From a wall the way may go on to a wall beside it, and from a ceiling to any wall
            uint32_t sides = groundBits & ground_flags::kEverySide;
            if ((sides & ground_flags::kFloor) != 0)
                sides |= ground_flags::kStep;
            else if ((groundBits & ground_flags::kStep) != 0)
                sides |= ground_flags::kFloor;
            if ((groundBits & (kWallsNorthSouth | kWallsEastWest)) != 0)
                sides |= (sides & kWallsNorthSouth) != 0 ? kWallsEastWest : kWallsNorthSouth;
            else if ((groundBits & ground_flags::kCeiling) != 0)
                sides |= kWallsNorthSouth | kWallsEastWest;

            // How far does ground of these kinds go on?
            int32_t end = index;
            while (end < stepCount && IsWalked(StepAt(end)) && (BitsOf(StepAt(end) + 4) & sides) != 0)
                ++end;
            if (end < stepCount)
                turn = end;

            // From there backwards: which is the last step that can be reached in a straight line?
            for (int32_t i = end - 1; i >= index; --i)
            {
                const uint32_t next = StepAt(i);
                const double x = Single(Real(next + 12) - Real(place)), z = Single(Real(next + 20) - Real(place + 8));
                const double y = Single(Real(next + 16) - Real(place + 4));
                const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
                if (std::fabs(distance) < Real(kAlmostNothing))
                    break;
                const double part = Single(one / distance);
                StoreFloat(way, Single(part * x));
                StoreFloat(way + 4, Single(y * part));
                StoreFloat(way + 8, Single(z * part));
                if (!(distance > zero))
                    break;
                Store32(frame.Address(4), way);
                Store8(frame.Address(31), 0);
                Store8(frame.Address(39), i == stepCount - 1 ? 1 : 0);
                Store8(frame.Address(47), 0);
                Store32(frame.Address(52), blockedEdges);
                Store32(frame.Address(60), obstacle);
                ctx.f1.f64 = width;
                ctx.f2.f64 = distance;
                if (!True(Call(ctx, base, path_find_obstacle, 0u, 0u, kNone, axis, isPositive, place, Load32(groundAt), Load32(next + 4))))
                    break;
                edgePart = Load16(obstacle + 12);
                edge = Load32(obstacle + 8);
                turn = i;
            }
        }
        else
        {
            turn = index;
            edgePart = Load16(steps + 4);
            jumpFor = Load32(step + 8);
            jumpKind = Load16(step);
        }
        if (turn == -1)
        {
            // The rest is straight: only the last step is needed
            Copy(out + uint32_t(count) * kStepSize, StepAt(stepCount - 1), kStepSize);
            ++count;
            isWhole = true;
            break;
        }

        // Go around the corner: a circle around it, as wide as the character
        const auto GoAroundCorner = [&] {
            const uint32_t target = StepAt(turn), order = (axis * 2 + isPositive) * kOrderSize;
            if (!isWalked || edge == kNone || edge == kNoEdge || !IsWalked(target))
                return false;
            Reorder(flatPlace, place, kFlatFirst + order);
            const auto FindCorner = [&](uint32_t side, uint32_t to) {
                Store32(frame.Address(4), to);
                ctx.f1.f64 = width;
                return True(Call(ctx, base, path_find_corner_of_obstacle, edgePart, flatPlace, 0u, edge, side, axis, isPositive));
            };
            const bool hasFirst = FindCorner(1, flatFirst), hasOther = FindCorner(0, flatOther);
            if (!hasFirst || !hasOther)
                return false;
            Reorder(flatBefore, turn > 0 ? target - kStepSize + kPlace : search + 12, kFlatFirst + order);
            Reorder(flatNext, target + kPlace, kFlatFirst + order);
            // On which side is it shorter? If that doesn't work, try the other
            uint32_t side = Call(ctx, base, path_choose_side, flatPlace, flatFirst, flatOther, flatBefore, flatNext);
            for (uint32_t i = 0; i < 2; ++i)
            {
                const bool isFirst = True(side);
                Copy(flatMiddle, isFirst ? flatFirst : flatOther, 12);
                ctx.f1.f64 = width;
                Call(ctx, base, circle_tangent_pair_point, flatPlace, flatMiddle, flatNext, 0u, side, axis, isPositive, flatCorner);
                Reorder(corner, flatCorner, kFlatBack + order);
                Call(ctx, base, points_test_line, place, Load32(groundAt), corner, Load32(kUsualPathSettings), blockedEdges, obstacle);
                if (Load8(obstacle) == 0)
                {
                    const uint32_t ground = Load32(obstacle + 16);
                    if (!True(Call(ctx, base, points_test_line, corner, ground, target + kPlace, Load32(target + 4), blockedEdges,
                        secondObstacle)))
                    {
                        Store32(groundAt, ground);
                        movesWith = Load16(target + kFrame);
                        Copy(place, corner, 12);
                        return true;
                    }
                }
                side = isFirst ? 0 : 1;
            }
            return false;
        };
        int32_t next = turn;
        if (!GoAroundCorner())
        {
            // Then go to the step before it; if that is where it is already, to the step itself
            const bool isFirst = turn == 0 || turn == index;
            const uint32_t target = StepAt(isFirst ? turn : turn - 1);
            if (isFirst)
                next = index + 1;
            Store32(groundAt, Load32(target + 4));
            movesWith = Load16(target + kFrame);
            Copy(place, target + kPlace, 12);
        }
        const uint32_t result = out + uint32_t(count) * kStepSize;
        Store32(result + 4, Load32(groundAt));
        Copy(result + kPlace, place, 12);
        Store16(result + kFrame, movesWith);
        Store16(result + 26, 0xFFFF);
        Store16(result + 2, Load16(step + 2));
        Store16(result, jumpKind != 0xFFFF ? Load16(step) : 0xFFFF);
        Store32(result + 8, jumpKind != 0xFFFF ? jumpFor : kNone);
        ++count;
        if (count >= kMostSteps)
            break;
        if (Load8(search + 73) == 0)
        {
            Call(ctx, base, ai_point_distance_squared, search + 12, result + kPlace);
            if (ctx.f1.f64 > Real(kFarEnough))
                break;
        }
        index = next;
    }
    Store16(countAt, uint32_t(count));
    if (!isWhole)
        Store8(isWholeAt, 0);
    return ctx.r3.u32;
})
