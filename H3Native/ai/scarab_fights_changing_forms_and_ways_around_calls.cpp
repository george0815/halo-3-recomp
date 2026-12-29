// Functions for the AI: how a Scarab fights, how flood creatures change their form, and on which side one goes around something.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(8250B430, actor_request_morph);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250C430, actor_find_place_and_go);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82570A10, clump_has_closer_actor);
H3_GAME_FUNCTION(82571C98, actor_go_to_enemy_and_check_way);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::EmptyGoal;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // {(2 bytes) which kind, +2 (2 bytes) bits, .., +24 what it's near, .., +36 and +40 how near}

    // What a character knows about where somebody is, who is known by the entry "known", or 0 {(2 bytes) bits, .., +24 where, .., +76 (2
    // bytes) what there is to look at: 0 the way they went, 1 a place, .., +80 where in the map of ways that is, +84 the place, .., +108 a
    // direction}
    uint32_t Facts(const PPCContext& ctx, uint32_t known)
    {
        const uint32_t tracking = Load32(known + 20);
        const uint32_t entry = tracking != kNone ? TlsElement(ctx, kTrackings, tracking, 256) : 0;
        return entry != 0 ? entry + 116 : 0;
    }

    // The game's own ticks for a second, as a fraction
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }

    // The character has nowhere to go any more
    void ClearGoal(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        constexpr uint32_t kGoal = 1724;
        const uint32_t data = Actor(ctx, actor);
        Store8(data + 1836, 0);
        Store32(data + 1892, kNone);
        Store16(data + 1896, 0);
        Store16(data + 2012, 0);
        Store16(data + 2014, 0);
        Store16(data + 1828, 0);
        Call(ctx, base, destination_initialize, data + kGoal);
    }

    // Does a character see its enemy {.., +30 (byte) two numbers of 4 bits, the upper one how well (1 to 7)}?
    bool IsSeen(uint32_t known) { return int8_t(Load8(known + 30)) >> 4 >= 1; }

    // The marks of a part of the map of ways, by where it is {(2 bytes) which map, +2 (2 bytes) which part}; 0 if there is none
    uint32_t SectorBits(PPCContext& ctx, uint8_t* base, uint32_t place)
    {
        const uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(place)));
        const uint32_t sector = Load32(map + 4) + uint32_t(Short(place + 2)) * 8;
        return sector != 0 ? Load16(sector) : 0;
    }

}

// Does a character go on with helping others that attack? As long as one of them is nearer to the enemy.
//   In:  r3 the character
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(82570B60, behavior_support_attack_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr uint32_t kFar = 0x820397E4;  // 6
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = Real(kFar);
    return True(Call(ctx, base, clump_has_closer_actor, ctx.r3.u32)) ? kGoOn : kStop;
})

// Chooses what a character does, one level down. The same as actor_behavior_choose_child, for behaviors that need nothing else.
//   In:  r3 the character; r4 (2 bytes) the level, 0 to 7; r5 passed on
//   Out: r3 = the behavior, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82570FD0, behavior_choose_child,
    { return Call(ctx, base, actor_behavior_choose_child, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32); })

// Lets a flood creature run to its enemy, and finds out whether its whole way is of the kind on which it can change its form.
//   In:  r3 the character; r4 where to put (byte) 1 if it is
//   Out: r3 (bool) it has a way
// (name unconfirmed)
H3_REPLACE_INT(82571C98, actor_go_to_enemy_and_check_way, {
    enum GoalState : uint32_t { kMoves = 1, kIsThere = 2 };
    constexpr uint32_t kCanMorph = 16, kStepSize = 28;  // (the mark's meaning is a guess)
    const uint32_t actor = ctx.r3.u32, out = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 208);
    uint32_t hasWay = 1;
    Call(ctx, base, actor_update_own_location, actor);
    if (Load8(data + 60) != 0)
    {
        const uint32_t enemy = Load32(data + 1196);
        hasWay = 0;
        if (enemy != kNone)
        {
            const uint32_t goal = EmptyGoal(frame.Address(16));
            Call(ctx, base, prop_reference_record_initialize, goal, enemy);
            hasWay = Call(ctx, base, actor_set_destination, actor, goal, 0u);
        }
    }

    const uint32_t path = data + 1836, own = data + 936;
    const uint32_t state = Load16(data + 1828);
    if (state == kIsThere)
        Store8(out, 1);
    else if (Load8(path) != 0 && state == kMoves && True(Call(ctx, base, pathfinding_sector_reference_valid, own))
        && (SectorBits(ctx, base, own) & kCanMorph) != 0)
    {
        // Where it stands is right. Now each step of its way
        const int32_t count = int8_t(Load8(path + 62));
        bool isRight = true;
        for (int32_t i = 0; i < count && isRight; ++i)
        {
            const uint32_t step = path + uint32_t(i) * kStepSize + 68;
            if (True(Call(ctx, base, pathfinding_sector_reference_valid, step)))
                isRight = (SectorBits(ctx, base, step) & kCanMorph) != 0;
        }
        Store8(out, isRight ? 1 : 0);
    }
    // Never while it hangs on a wall {.., +358 (2 bytes) where the state of its body is}
    if (const uint32_t body = Load32(data + 20); body != kNone)
    {
        const uint32_t unit = Data(ctx, body);
        if (Load32(unit + uint32_t(Short(unit + 358))) == h3::native::motor_states::kClimb)
            Store8(out, 0);
    }
    return hasWay;
})

// What does a flood creature do that sneaks around and wants to change its form? It goes to a good place, and then changes.
//   In:  r3 the character {.., +1166 (byte) a detail, .., +1168 (2 bytes) into which form: 0 shoots, 1 a tank, 2 sneaks, +1170 (2 bytes)
//        how important that is}
//   Out: r3 = 1
H3_REPLACE_INT(82571EF0, behavior_stealth_morph_decide, {
    enum Form : int32_t { kShoots = 0, kTank = 1 };
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 48);
    const uint32_t mayChange = frame.Address(0);
    const int32_t form = Short(data + 1168);
    Store8(mayChange, 0);
    if (form != kShoots && Short(data + 1170) < 1)
    {
        // A tank has to be on its way to the enemy; the others can change anywhere
        if (form == kTank)
            Call(ctx, base, actor_go_to_enemy_and_check_way, actor, mayChange);
        else
            Store8(mayChange, 1);
    }
    else if (Load8(data + 60) != 0)
        Call(ctx, base, actor_find_place_and_go, actor, uint32_t(form), mayChange, 0u, 0u, 1u, 1u);
    // It is where it wanted to be: now it changes
    if (Load8(mayChange) != 0)
        Call(ctx, base, actor_change_form, actor, uint32_t(form), uint32_t(Load8(data + 1166)), 1u);
    return 1;
})

// What does a flood creature do that shoots and has been found behind its cover? It changes into the form that can run, and finds another
// place; there it wants to be one that shoots again.
//   In:  r3 the character
//   Out: r3 = 1, or 0 if there is no such place
H3_REPLACE_INT(825739A0, behavior_ranged_uncover_decide, {
    enum Form : uint32_t { kShoots = 0, kSneaks = 2 };
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // It has to stay where it is, so it goes on shooting
    if (Load8(Actor(ctx, actor) + 60) == 0)
        return 1;
    if (!True(Call(ctx, base, actor_find_place_and_go, actor, 0u, 0u, 0u, 0u, 0u, 0u)))
        return 0;
    // Run there, and shoot again when it has arrived
    Call(ctx, base, actor_change_form, actor, uint32_t(kSneaks), 0u, 0u);
    Call(ctx, base, actor_request_morph, actor, uint32_t(kShoots), 0u, 0u, 0u);
    return 1;
})

// Does a Scarab go on fighting? As long as it sees its enemy, and that one hasn't got away.
//   In:  r3 the character; r4 the behavior's memory {.., +37 (byte) it is over}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(82574338, behavior_scarab_fight_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    const uint32_t known = TlsElement(ctx, kProps, Load32(Actor(ctx, ctx.r3.u32) + 1196), 60);
    return IsSeen(known) && Load8(ctx.r4.u32 + 37) == 0 ? kGoOn : kStop;
})

// What does a Scarab do in a fight? Far away from its enemy it goes there, or to a place from where it can shoot; near enough it stops;
// and too near it steps back. Its gun always looks at the enemy, or for some seconds at where the enemy was.
//   In:  r3 the character; r4 the behavior's memory {.., +36 (byte) there is no room behind it, +37 (byte) it is over}
//   Out: r3 = 1
H3_REPLACE_INT(825743C8, behavior_scarab_fight_decide, {
    enum LookKind : uint32_t { kAtTheEnemy = 2, kAtAPlace = 3, kStrongly = 4 };
    constexpr uint32_t kUsualNear = 0x82021734, kUsualFar = 0x8202AF7C;                          // 14; (how near and how far it wants to be)
    constexpr uint32_t kJustThere = 0x820334A8, kUsualWidth = 0x82026480, kForward = 0x8203AACC;  // 0.01; 8; (1, 0, 0)
    constexpr uint32_t kNoPosition = 0x8272D274, kReach = 0x82022850, kSecondsAfter = 0x820397E8;
    constexpr uint32_t kUnits = 4099, kQuerySize = 5924, kIsThere = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    const uint32_t known = TlsElement(ctx, kProps, Load32(data + 1196), 60), object = Load32(known + 16);
    GuestFrame frame(ctx, base, 6528);
    // Only against a person, a vehicle or another Scarab
    if (object == kNone || (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kUnits) == 0)
        return 1;
    const uint32_t position = Call(ctx, base, prop_reference_position, known);

    // How near and how far this kind of character wants to be {.., +16 which kind it is made from, .., +360 how many, +364 where}
    double nearest = Real(kUsualNear), farthest = Real(kUsualFar);
    for (uint32_t kind = Load32(data + 92); kind != kNone;)
    {
        const uint32_t character = TagOf(kind);
        if (int32_t(Load32(character + 360)) > 0)
        {
            if (const uint32_t properties = Load32(character + 364); properties != 0)
            {
                nearest = Real(properties);
                farthest = Real(properties + 4);
            }
            break;
        }
        kind = Load32(character + 16);
    }

    const double distance = Real(known + 52);
    bool goesThere = false, findsPlace = false, isDone = false;
    const uint32_t direction = frame.Address(64), start = frame.Address(88);
    if (distance < nearest && IsSeen(known))
    {
        // Too near. Is there room behind it?
        if (Load8(memory + 36) == 0)
        {
            ClearGoal(ctx, base, actor);
            if (distance > Real(kJustThere))
            {
                Call(ctx, base, actor_update_own_location, actor);
                if (True(Call(ctx, base, pathfinding_sector_reference_valid, data + 936)))
                {
                    const uint32_t vehicle = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, Load32(data + 20))));
                    const double width = vehicle != 0 ? Real(vehicle + 36) : Real(kUsualWidth), zero = Real(kZero);
                    StoreFloat(direction, Single(Real(data + 856) - Real(position + 4)));
                    StoreFloat(direction + 8, zero);
                    StoreFloat(direction + 4, Single(Real(data + 860) - Real(position + 8)));
                    Call(ctx, base, vector3d_normalize, direction);
                    if (ctx.f1.f64 == zero)
                        Copy(direction, kForward, 12);
                    Call(ctx, base, ai_point_get_world_position, data + 920, start);
                    // (see path_find_obstacle for these)
                    Store32(frame.Address(52), 0);
                    Store32(frame.Address(60), frame.Address(224));
                    Store32(frame.Address(4), direction);
                    Store8(frame.Address(47), 0);
                    Store8(frame.Address(39), 0);
                    Store8(frame.Address(31), 0);
                    ctx.f1.f64 = width;
                    ctx.f2.f64 = nearest;
                    if (True(Call(ctx, base, path_find_obstacle, 0u, 0u, kNone, 2u, 1u, start, Load32(data + 936),
                        Load32(kUsualPathSettings))))
                    {
                        findsPlace = true;
                        Store8(memory + 36, 1);
                    }
                    else
                    {
                        // Yes: step back
                        for (uint32_t i = 0; i < 12; i += 4)
                            StoreFloat(direction + i, Single(Real(direction + i) * nearest));
                        Store8(data + 1568, 1);
                        Copy(data + 1576, direction, 12);
                    }
                }
            }
        }
        else
            findsPlace = true;
    }
    else if (distance < farthest && IsSeen(known))
    {
        // Just right: stand still
        Store8(memory + 36, 0);
        ClearGoal(ctx, base, actor);
        isDone = true;
    }
    else
    {
        goesThere = true;
        Store8(memory + 36, 0);
    }

    if (Load8(data + 60) != 0)
    {
        if (goesThere)
        {
            Call(ctx, base, target_find_way_place, actor, Load32(data + 1196));
            if (True(Call(ctx, base, pathfinding_sector_reference_valid, position + 72)))
            {
                const uint32_t goal = EmptyGoal(frame.Address(112));
                Call(ctx, base, prop_reference_record_initialize, goal, Load32(data + 1196));
                StoreFloat(goal + 40, Real(kReach));
                Call(ctx, base, actor_set_destination, actor, goal, 0u);
            }
            else
                findsPlace = true;
        }
        if (findsPlace)
        {
            // A place from where it can shoot
            const uint32_t query = frame.Address(400), details = frame.Address(256), sector = frame.Address(80), usesBuffer = frame.Address(76);
            for (uint32_t at = 0; at < kQuerySize; at += 4)
                Store32(query + at, 0);
            StoreFloat(query + 2256, nearest);
            Store16(query, 0);
            StoreFloat(query + 2260, farthest);
            StoreFloat(query + 2264, farthest);
            const uint32_t buffer = Call(ctx, base, shared_buffer_take), bufferAt = direction;
            Store32(bufferAt, buffer);
            const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actor, query, details, sector, buffer, usesBuffer);
            if (place != Load32(kNoPosition))
                Call(ctx, base, actor_set_firing_position, actor, place, details, Load32(sector), Load8(usesBuffer) != 0 ? buffer : 0u, 1u);
            Call(ctx, base, shared_buffer_release, bufferAt);
        }
        if (Load16(data + 1828) == kIsThere)
            isDone = true;
    }

    // Look and aim at the enemy
    Store16(data + 1536, kAtTheEnemy);
    Store32(data + 1540, kAtTheEnemy);
    Store16(data + 1512, kStrongly);
    Store32(data + 1516, kAtTheEnemy);
    if (distance < nearest)
    {
        if (isDone && !IsSeen(known))
            Store8(memory + 37, 1);
        return 1;
    }
    Store8(data + 1636, 1);
    if (IsSeen(known))
        return 1;
    // It has lost the enemy: for some seconds it still looks and shoots at where they were {.., +16 when that was, .., +24 where}
    const uint32_t facts = Facts(ctx, known);
    const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(facts + 16));
    if (since < ppc::Fctiwz(Single(TicksPerSecond(ctx) * Real(kSecondsAfter) + Real(kHalf))))
    {
        const uint32_t place = facts + 24;
        Call(ctx, base, ai_point_get_world_position, place, direction);
        Store16(data + 1512, kStrongly);
        Store32(data + 1516, kAtAPlace);
        Copy(data + 1520, direction, 12);
        Store16(data + 1536, kAtTheEnemy);
        Store32(data + 1540, kAtAPlace);
        Copy(data + 1544, direction, 12);
        Store8(data + 1660, 1);
        Store32(data + 1640, kAtTheEnemy);
        Copy(data + 1644, place, 16);
    }
    else if (isDone)
        Store8(memory + 37, 1);
    return 1;
})

// Does a Scarab go on being in combat? As long as it has an enemy.
//   In:  r3 the character
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(82574B18, behavior_scarab_combat_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    return Load32(Actor(ctx, ctx.r3.u32) + 1196) == kNone ? kStop : kGoOn;
})

// On which side of something in the way does one go around it? If its two edges are on different sides of the line, on the side where one
// has to turn less; and if both are on the same side, by the shorter way.
//   In:  r3 from where; r4 the edge on the first side; r5 the edge on the other side; r6 where the way meets the thing; r7 to where; all
//        {x, +4 y}
//   Out: r3 = 1 the first side, 0 the other one
// (name unconfirmed)
H3_REPLACE_INT(82575AB0, path_choose_side, {
    constexpr uint32_t kNearlyNothing = 0x82000DC0, kFullTurn = 0x820249C8;  // the first has 8 bytes
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, middle = ctx.r6.u32, to = ctx.r7.u32;
    GuestFrame frame(ctx, base, 176);
    const double zero = Real(kZero), middleX = Real(middle), middleY = Real(middle + 4), toX = Real(to), toY = Real(to + 4);
    // The direction from the thing to the end
    const double y = Single(toY - middleY), x = Single(toX - middleX);
    const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
    if (std::fabs(length) < Real(kAlmostNothing))
        return 1;
    const double scale = Single(Real(kOne) / length), aheadX = Single(scale * x), aheadY = Single(scale * y);
    if (!(length > zero))
        return 1;

    // The direction from one place to another, with the length 1
    const auto Direction = [&](uint32_t out, double fromX, double fromY, double endX, double endY) {
        StoreFloat(out, Single(endX - fromX));
        StoreFloat(out + 4, Single(endY - fromY));
        Call(ctx, base, vector2d_normalize, out);
        return out;
    };
    const double firstX = Real(first), firstY = Real(first + 4);
    const uint32_t firstToMiddle = Direction(frame.Address(0), firstX, firstY, middleX, middleY);
    const double secondX = Real(second), secondY = Real(second + 4);
    const uint32_t secondToMiddle = Direction(frame.Address(8), secondX, secondY, middleX, middleY);

    // On which side of the line is each edge? More or less than zero (that is what a "cross product" tells)
    const double nothing = std::bit_cast<double>(Load64(kNearlyNothing));
    const auto Side = [&](uint32_t vector) {
        const double side = Single(Real(vector + 4) * aheadX + Single(Real(vector) * -aheadY));
        return std::fabs(side) < nothing ? zero : side;
    };
    const double sideOfSecond = Side(secondToMiddle), sideOfFirst = Side(firstToMiddle);
    const double fromX = Real(from), fromY = Real(from + 4);
    // One edge on each side: which way around is shorter?
    if (Single(sideOfFirst * sideOfSecond) < zero)
    {
        const auto Distance = [](double aX, double aY, double bX, double bY) {
            const double dX = Single(aX - bX), dY = Single(aY - bY);
            return Single(std::sqrt(Single(dY * dY + Single(dX * dX))));
        };
        const double byFirst = Single(Distance(firstX, firstY, fromX, fromY) + Distance(firstX, firstY, toX, toY));
        const double bySecond = Single(Distance(secondX, secondY, fromX, fromY) + Distance(secondX, secondY, toX, toY));
        return byFirst < bySecond ? 1 : 0;
    }

    // Both on the same side. How far does one turn at each edge? To the left is more than zero, to the right less
    const uint32_t firstToFrom = Direction(frame.Address(16), firstX, firstY, fromX, fromY);
    const uint32_t secondToFrom = Direction(frame.Address(32), secondX, secondY, fromX, fromY);
    const uint32_t firstToEnd = Direction(frame.Address(24), firstX, firstY, toX, toY);
    const uint32_t secondToEnd = Direction(frame.Address(40), secondX, secondY, toX, toY);
    const auto Angle = [&](uint32_t begin, uint32_t end) {
        Call(ctx, base, vector2d_angle_between, begin, end);
        return ctx.f1.f64;
    };
    const double turnFirst = Angle(firstToFrom, firstToMiddle);
    double thenFirst = Angle(firstToMiddle, firstToEnd);
    const double turnSecond = Angle(secondToFrom, secondToMiddle);
    double thenSecond = Angle(secondToMiddle, secondToEnd);
    if (thenSecond > zero)
        thenSecond = Single(thenSecond - Real(kFullTurn));
    if (thenFirst < zero)
        thenFirst = Single(thenFirst + Real(kFullTurn));
    return Single(thenFirst + turnFirst) < -Single(thenSecond + turnSecond) ? 1 : 0;
})
