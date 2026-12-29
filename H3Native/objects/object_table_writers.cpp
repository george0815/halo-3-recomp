// Several functions around objects that work with tables: how far an animation moves a character, what is in the way of an actor, which rooms can be
// seen from a room, and the weights on the mixing boards that let several animations play on one body at the same time.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/mixing_boards.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(82362810, vehicle_mixing_board_reset);
H3_GAME_FUNCTION(82362B50, vehicle_mixing_board_set_up);
H3_GAME_FUNCTION(824FAD58, user_record_find);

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

    namespace boards = h3::native::mixing_boards;

    // The kinds of entries on a mixing board that are used here (see types/mixing_boards.h)
    enum Kind : uint32_t
    {
        kWeights = 0,
        kOverlays = 1,
        kValues = 2,
        kAims = 3
    };
    // How an entry depends on a weight: it counts as much as that, or as much as the rest of it
    enum How : uint32_t
    {
        kAsMuch = 1,
        kRest = 2
    };

    // One entry on the mixing board of an animation state {+116 which of the three boards, +176 the entries}
    uint32_t BoardEntry(uint32_t state, Kind kind, uint32_t number)
    {
        // The board says where the entries of a kind begin
        const uint32_t which = Load32(state + 116), board = which > 2 ? 0 : boards::kBoards + which * boards::kBoardSize;
        return state + 176 + Load32(board + 20 + kind * 8) + Load32(boards::kEntrySizes + kind * 4) * number;
    }

    // Lets an entry depend on a weight. The weights keep that at another place than the others
    void DependsOn(uint32_t state, Kind kind, uint32_t number, How how, uint32_t weight)
    {
        const uint32_t entry = BoardEntry(state, kind, number);
        Store8(entry + (kind == kWeights ? 10 : 16), how);
        Store8(entry + (kind == kWeights ? 11 : 15), weight);
    }

    // Lets a weight go to nothing at once
    void WeightToNothing(uint32_t state, uint32_t number)
    {
        constexpr uint32_t kNothing = 1;
        const uint32_t weight = BoardEntry(state, kWeights, number);
        Store16(weight + 2, Load16(weight));
        Store16(weight + 4, 0);
        Store16(weight + 6, 0);
        Store8(weight + 9, kNothing);
        Store16(weight, Load16(boards::kWeightGoals + kNothing * 2));
    }

    // The animation state of an object: +336 says how far behind the start of its data
    uint32_t AnimationState(uint32_t object)
    {
        return object + SignedShort(object + 336);
    }
}

// Gives how far an animation moves a character in one picture: ahead, to the side, up, and how much it turns.
//   In:  r3 {+0 the animation's data, +4 header {+0, +1, +6 and +12 how long the parts are that come first}, +9 what it has: 1 ahead and to
//          the side, 2 turning too, 3 up as well}; r4 picture; r5 where to put the way; r6 where to put the turning
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820E22A8, keyframe_value_get, {
    const uint32_t movement = ctx.r3.u32, picture = ctx.r4.u32, way = ctx.r5.u32, turning = ctx.r6.u32;
    // Whatever isn't there is 0
    StoreFloat(turning, Real(kZero));
    Copy(way, kZeroVector, 12);
    const uint32_t kind = Load8(movement + 9);
    if (kind < 1 || kind > 3)
        return movement;
    // Which key it is, behind all the parts of the data that come before. A key has 2, 3 or 4 numbers
    const uint32_t header = Load32(movement + 4), keyBytes = (kind + 1) * 4;
    const uint32_t parts = Load32(header + 12) + Signed8(Load8(header)) + Signed8(Load8(header + 1)) + SignedShort(header + 6);
    const uint32_t key = Load32(movement) + parts + Signed16(picture) * keyBytes;
    const uint32_t leftover = kind == 3 ? Load8(header) : kind == 2 ? Load8(header + 1) : movement;
    // First the way, then how much it turns
    const uint32_t wayBytes = kind == 3 ? 12 : 8;
    for (uint32_t i = 0; i < wayBytes; i += 4)
        StoreFloat(way + i, Real(key + i));
    if (kind != 1)
        StoreFloat(turning, Real(key + wayBytes));
    return leftover;
})

// Finds what is in the way of an actor who goes in one direction. Seen from above, all obstacles are circles.
//   In:  r3 obstacles {+2 how many, from +12 on 20 bytes each: {+0 flags, +2 its number, +8 and +12 the middle, +16 the radius}}; r4 one that
//          doesn't count, or NONE; r5 from where; r6 direction; r9 1 skips those with flag 1; r10 where to put it {+0 how far, +4 which, +6 its
//          number}; f1 how wide the actor is; f2 how far to look
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C99D8, circle_nearest_hit, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t obstacles = ctx.r3.u32, ignored = ctx.r4.u32, from = ctx.r5.u32, direction = ctx.r6.u32, skipsSome = ctx.r9.u32,
                   nearest = ctx.r10.u32;
    constexpr uint32_t kObstacleBytes = 20;
    const double width = ctx.f1.f64, zero = Real(kZero);
    // Nothing found yet: as far as we look
    StoreFloat(nearest, ctx.f2.f64);
    Store16(nearest + 4, kNone);
    Store16(nearest + 6, kNone);
    double nearestMiddle = Real(kLargest);
    const int32_t count = SignedShort(obstacles + 2), left = Signed16(ignored);
    for (int32_t i = 0; i < count; i++)
    {
        const uint32_t obstacle = obstacles + 12 + uint32_t(i) * kObstacleBytes;
        if (i == left || (True(skipsSome) && (Load16(obstacle) & 1) != 0))
            continue;
        // How far is it to the middle, and how much of that is ahead? Below 0: it is behind the actor
        const double x = Single(Real(obstacle + 8) - Real(from)), y = Single(Real(obstacle + 12) - Real(from + 4));
        const double ahead = Single(Real(direction + 4) * y + Single(Real(direction) * x));
        if (!(ahead > zero))
            continue;
        // Where does the line meet the circle? Instead of a wide actor and a circle: a point and a wider circle.
        // That is a quadratic equation. In the circle already: 0
        const double radius = Single(Real(obstacle + 16) + width), middle = Single(x * x + Single(y * y)), outside = Single(middle - radius * radius);
        double distance = zero;
        if (outside > zero)
        {
            // It goes past when there is no solution. The smaller one of two is where the circle begins
            const double rest = Single(ahead * ahead - outside);
            if (rest < zero)
                continue;
            distance = Single(ahead - Single(std::sqrt(rest)));
        }
        // Nearer than what was found so far? When it is the same: the one whose middle is nearer
        const double best = Real(nearest);
        if (!(best > distance) && !(best == distance && middle < nearestMiddle))
            continue;
        const uint32_t number = Load16(obstacle + 2);
        StoreFloat(nearest, distance);
        nearestMiddle = middle;
        Store16(nearest + 4, uint32_t(i));
        Store16(nearest + 6, number);
    }
    return Load16(nearest + 4) != 0xFFFF;
})

// Finds for a room of the level which rooms can be seen from it: one list for each part of the level ("cluster pvs").
//   In:  r3 the level's definition {+24 its parts, +64 what can be seen, +88 the sets of parts that are loaded together}; r4 where to put it
//          {16 addresses of lists, 16 times how many rooms}; r5 which set; r6 the room {part << 8 | number}; r7 1 when all doors are closed
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820B0858, definition_bit_pairs_fill, {
    const uint32_t level = ctx.r3.u32, out = ctx.r4.u32, whichSet = ctx.r5.u32, room = ctx.r6.u32, doorsAreClosed = ctx.r7.u32;
    constexpr uint32_t kParts = 16, kPartBytes = 108, kSetBytes = 36, kSeenBytes = 44, kSeenFromPartBytes = 84, kListBytes = 12;
    // The room goes over the stack of the caller
    Store16(ctx.r1.u32 + 46, room);
    const uint32_t definition = TagData(level), set = Load32(definition + 88) + whichSet * kSetBytes;
    const uint32_t seen = Load32(definition + 64) + Load32(set + 4) * kSeenBytes;
    // There is only something for the parts that belong to the set, one bit each (+12). So count the bits up to the room's part to find its place
    const uint32_t upToPart = objects::ShiftBit(Signed8(room >> 8) + 1) - 1, place = uint32_t(std::popcount(Load32(set + 12) & upToPart)) - 1;
    const uint32_t seenFromPart = Load32(seen + 24) + place * kSeenFromPartBytes + (True(doorsAreClosed) ? 12 : 0);
    const uint32_t seenFromRoom = Load32(seenFromPart + 4) + (room & 0xFF) * kListBytes;
    uint32_t found = 0;
    for (uint32_t part = 0; part < kParts; part++)
    {
        // Nothing for a part that isn't loaded
        uint32_t list = 0, rooms = 0;
        if ((Load32(set + 12) >> part & 1) != 0)
        {
            const uint32_t partTag = Load32(Load32(definition + 24) + part * kPartBytes + 12);
            list = Load32(Load32(seenFromRoom + 4) + found * kListBytes + 4);
            rooms = Load32(TagData(partTag) + 180);
            found++;
        }
        Store32(out + part * 4, list);
        Store32(out + 64 + part * 4, rooms);
    }
    return seenFromRoom;
})

// Sets the weights that all mixing boards have to nothing: aiming, looking, the overlay, and the weapon that is lowered.
//   In:  r3 object
//   Out: r3 is a leftover
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_INT(82362810, vehicle_mixing_board_reset, {
    const uint32_t object = ctx.r3.u32;
    const uint32_t state = AnimationState(Data(ctx, object));
    // (Only an object at address 0 could have a state at 0, but the original checks it)
    if (state == 0)
        return object;
    for (uint32_t weight : {boards::kWeaponDown, boards::kAimOn, boards::kLookOn, boards::kOverlayOn})
        WeightToNothing(state, weight);
    return boards::kBoards;
})

// Sets which entry of a vehicle's mixing board depends on which weight.
//   In:  r3 the animation state
//   Out: r3 as it came
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_INT(82362B50, vehicle_mixing_board_set_up, {
    const uint32_t state = ctx.r3.u32;
    DependsOn(state, kOverlays, boards::kOverlay, kAsMuch, boards::kOverlayOn);
    // The pose for aiming with a raised weapon counts as much as the one for a lowered weapon doesn't. Together they count as much as "aim_on"
    DependsOn(state, kAims, boards::kAimWeaponUp, kRest, boards::kWeaponDown);
    DependsOn(state, kAims, boards::kAimWeaponDown, kAsMuch, boards::kWeaponDown);
    DependsOn(state, kWeights, boards::kWeaponDown, kAsMuch, boards::kAimOn);
    // The same for looking
    DependsOn(state, kAims, boards::kLook, kRest, boards::kUseLookDown);
    DependsOn(state, kAims, boards::kLookWeaponDown, kAsMuch, boards::kUseLookDown);
    DependsOn(state, kWeights, boards::kUseLookDown, kAsMuch, boards::kLookOn);
    return state;
})

// Sets which entry of a biped's mixing board depends on which weight: the same as for vehicles, and three more.
//   In:  r3 the animation state
//   Out: r3 as it came
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_INT(82348518, biped_mixing_board_set_up, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, vehicle_mixing_board_set_up, state);
    // Where the left hand holds the weapon
    DependsOn(state, kValues, boards::kOffset2, kAsMuch, boards::kWeaponIk);
    DependsOn(state, kValues, boards::kGrip2, kAsMuch, boards::kWeaponIk);
    // What hangs and swings
    DependsOn(state, kAims, boards::kPendulum, kAsMuch, boards::kPendulumOn);
    return state;
})

// Lets the leaves of a place where leaves fall get older. Those that are too old vanish.
//   In:  r3 the place {+8 its definition {+32 for how many seconds a leaf lives}, +12 64 leaves of 36 bytes: {+6 flags: 1 it is there, +32 its
//          age in quarters of a tick}}; f1 how many seconds have passed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8236B100, timed_flags_expire, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t place = ctx.r3.u32;
    constexpr uint32_t kPlaceBytes = 2380, kLeaves = 64, kLeafBytes = 36, kIsThere = 1;
    constexpr uint32_t kQuartersPerTick = 0x8202A1A4, kTicksPerQuarter = 0x82033BC0;  // 4.0 and 0.25
    const double seconds = ctx.f1.f64;
    const uint32_t entry = TlsElement(ctx, tls::kLeafSystems, place, kPlaceBytes), definition = TagData(Load32(entry + 8));
    const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals), stack = ctx.r1.u32 - 48;
    for (uint32_t i = 0; i < kLeaves; i++)
    {
        const uint32_t leaf = entry + 12 + i * kLeafBytes, flags = Load8(leaf + 6);
        if ((flags & kIsThere) == 0)
            continue;
        // It gets older. All these numbers go over the stack
        const int64_t before = Load16(leaf + 32), ticksPerSecond = int16_t(Load16(clock + 4));
        Store64(stack, uint64_t(before));
        Store64(stack + 8, uint64_t(ticksPerSecond));
        const double passed = Single(Single(double(ticksPerSecond)) * seconds);
        Store64(stack + 16, uint64_t(ppc::Fctidz(Single(passed * Real(kQuartersPerTick) + Single(double(before))))));
        Store16(leaf + 32, Load16(stack + 22));
        // How many seconds are that? Is it too old?
        const int64_t age = Load16(leaf + 32), ticksPerSecondNow = int16_t(Load16(clock + 4));
        Store64(stack + 24, uint64_t(age));
        Store64(stack + 32, uint64_t(ticksPerSecondNow));
        const double ticks = Single(Single(double(age)) * Real(kTicksPerQuarter));
        if (!(Single(ticks / Single(double(ticksPerSecondNow))) < Real(definition + 32)))
            Store8(leaf + 6, flags & ~kIsThere);
    }
    return place;
})

// Lets an object move first in each tick, together with the same "early mover" as the one it comes from. Or not, if that one doesn't.
//   In:  r3 the one it comes from; r4 object {+164 the number of the early mover, +172 flags: 2, 4 and 8 belong to that}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232F468, object_inherit_root_slot_flags, {
    const uint32_t parent = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kFlags = 2 | 4 | 8, kNumbers = 9728;
    const uint32_t data = Data(ctx, object);
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = Call(ctx, base, object_group_index_get, parent);
    // First take it away from its old one
    Store32(data + 164, kNone);
    Store32(data + 172, Load32(data + 172) & ~kFlags);
    if (index == kNone || Load32(TlsSlot(ctx, tls::kEarlyMovers) + kNumbers + index * 4) == kNone)
        return index;
    // Then take over what the parent has
    const uint32_t parentData = Data(ctx, parent);
    Store32(data + 164, Load32(parentData + 164));
    Store32(data + 172, Load32(data + 172) | (Load32(parentData + 172) & kFlags));
    return index;
})

// Sets seven weights of a biped's mixing board to nothing: those of vehicle_mixing_board_reset, and three that only bipeds have.
//   In:  r3 biped
//   Out: r3 is a leftover
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_INT(823483B0, biped_mixing_board_reset, {
    const uint32_t biped = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = AnimationState(Data(ctx, biped));
    for (uint32_t weight : {boards::kWeaponIk, boards::kModeIk, boards::kPendulumOn})
        WeightToNothing(state, weight);
    return Call(ctx, base, vehicle_mixing_board_reset, biped);
})

// Gives in which direction a player looks, and whether they see an enemy there (or did less than a tenth of a second ago).
//   In:  r3 unit {+380 its player, +424 where it looks}; r4 where to put the direction (12 bytes)
//   Out: r3 = 1 or 0. Without a player: 0, and no direction
// (name unconfirmed)
H3_REPLACE_INT(824FB688, object_recent_entry_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unit = ctx.r3.u32, direction = ctx.r4.u32;
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit), player = Load32(data + 380);
    if (player == kNone)
        return 0;
    // What the computer players know about them {+14 for how many ticks they haven't seen an enemy}
    const uint32_t known = Call(ctx, base, user_record_find, player);
    if (known == 0)
        return 0;
    // A tenth of a second in ticks, plus a half to round to the nearest. Both numbers go over the stack
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(frame.Address(0), ToWhole(Single(Single(double(int32_t(ticksPerSecond))) * Real(kTenth) + Real(kHalf))));
    const bool seesEnemy = int32_t(Load16(known + 14)) < int32_t(Load32(frame.Address(0)));
    Copy(direction, data + 424, 12);
    return seesEnemy;
})
