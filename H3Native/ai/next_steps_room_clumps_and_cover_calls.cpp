// Ways, cover and clumps: which steps lead on from a place, which actors can go to make room, what a clump of actors knows of its targets, who has
// reserved which place, moving cover behind an object, and the room that a flock takes up.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/way_links.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AC2E8, attachment_get_world_matrix);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CB690, actor_get_squad_role_value);
H3_GAME_FUNCTION(820CB910, actor_get_target_morph_form);
H3_GAME_FUNCTION(820CB988, actor_mobility_get);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CDF30, path_step_describe);
H3_GAME_FUNCTION(820CF038, path_machine_reference_open);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CCC8, object_marker_point_get);
H3_GAME_FUNCTION(825191C0, actor_get_charge_limits);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(82528858, structure_bsp_find_connected_portal);
H3_GAME_FUNCTION(82528E58, path_jump_is_possible);
H3_GAME_FUNCTION(82553A90, actor_forget_old_targets);
H3_GAME_FUNCTION(825568C0, target_initialize);
H3_GAME_FUNCTION(82556D18, actor_clump_new_target);
H3_GAME_FUNCTION(82556F48, target_merge);
H3_GAME_FUNCTION(82557400, actor_clump_delete_prop);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(82559218, reservation_close);
H3_GAME_FUNCTION(82559778, moving_cover_new);
H3_GAME_FUNCTION(82564678, clump_choose_line_about_target);
H3_GAME_FUNCTION(8256E7F0, way_is_free_of_obstacles);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kUpwards = 0x8203AAE4;  // (0, 0, 1)
    constexpr uint32_t kClumpSize = 264, kTargetSize = 196, kReservationSize = 204;
    constexpr uint32_t kFlockSize = 76, kFifteen = 0x82022BBC, kSmallest = 0x82022024;

    uint32_t Extended(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }

    // The next object of the group that an object belongs to, or -1
    uint32_t NextInGroup(uint32_t data)
    {
        const uint32_t part = uint32_t(Short(data + 374)) + data;
        return part != 0 ? Load32(part + 4) : kNone;
    }

    // How many ticks 15 seconds are
    uint32_t FifteenSeconds(const PPCContext& ctx)
    {
        const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(ppc::Fctiwz(Single(rate * LoadFloat(kFifteen) + LoadFloat(kHalf))));
    }

    // The square of the distance from an actor to a place
    double DistanceSquared(uint32_t actor, uint32_t place)
    {
        const double y = Single(LoadFloat(actor + 860) - LoadFloat(place + 4)), z = Single(LoadFloat(actor + 864) - LoadFloat(place + 8));
        const double x = Single(LoadFloat(actor + 856) - LoadFloat(place));
        return Single(x * x + Single(z * z + Single(y * y)));
    }

    // Writes into a step the edge of the walkable ground that it goes over: where it begins, and from there to its end.
    //   data: the walkable ground {+52 corners}, link: the edge {two corners, 2 bytes each}
    void StoreEdge(uint32_t step, uint32_t data, uint32_t link)
    {
        const uint32_t from = Load32(data + 52) + uint32_t(Load16(link)) * 12, to = Load32(data + 52) + uint32_t(Load16(link + 2)) * 12;
        Copy(step + 16, from, 12);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(step + 32 + i, Single(LoadFloat(to + i) - LoadFloat(from + i)));
    }
}

// All steps that an actor could take next on its way: over the edges of its piece of the walkable ground, and along the links of that piece
// for jumping, pulling oneself up, and going into another part of the level (see types/way_links.h).
//   In:  r3 where it is {.., +2 (2 bytes) .., +8 {part of the level, piece of ground}, +24 the place, +36 (2 bytes) what it moves with}
//        r4 where to put the steps, 48 bytes each, 100 at most: {part of the level, piece, +4 the flags of that, +8 which kind of link, or
//        -1, +10 whose numbers, +12 which edge or link, +16 where, +28 what that moves with, +30 -1, +32 from there to its end, +44 it is
//        narrow, +45 but that doesn't matter (bytes)}
//        r5 the search {+74 (byte), +0x280BC one bit for each kind of link that it uses, +0x280C0 what the actor can do, +0x280C4 one bit
//        for each height that it can jump, +0x280C8 (byte) 1 = any height}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82552180, path_get_next_steps, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kKinds = 0x280BC, kAbilities = 0x280C0, kHeights = 0x280C4, kAnyHeight = 0x280C8, kZeroPlace = 0x8203AA90;
    constexpr uint32_t kEdges = 16, kCorners = 52, kLinkCount = 72, kLinks = 76;  // in the walkable ground
    constexpr uint32_t kStepSize = 48, kNoIndex = 0xFFFF;
    constexpr int32_t kMost = 100;
    const uint32_t from = ctx.r3.u32, steps = ctx.r4.u32, search = ctx.r5.u32, part = Load16(from + 8);
    GuestFrame frame(ctx, base, 256);
    const auto Ground = [&](uint32_t which) { return Call(ctx, base, structure_bsp_get_pathfinding_data, which); };
    const uint32_t ground = Ground(part), movesWith = Load16(from + 36), piece = Load16(from + 10), pieces = Load32(ground + 4);
    const uint32_t here = Load32(Ground(part) + 4) + Signed16(piece) * 8;
    const auto LinkAt = [&](uint32_t which) { return Load32(ground + kLinks) + which * way_links::kSize; };
    const auto FlagsOf = [&](uint32_t which) { return uint32_t(Load16(pieces + which * 8)); };
    int32_t count = 0;

    // Writes a step, except for the places
    struct Step
    {
        uint32_t part, piece, flags;  // where it leads to
        uint32_t kind, owner, which;  // the kind of the link, or kNone for an edge; in which part of the level that is, and its number there
        uint32_t movesWith;
        bool isNarrow, isNarrowAllowed;
    };
    const auto StepAt = [&] { return steps + uint32_t(count) * kStepSize; };
    const auto AddStep = [&](const Step& to) {
        const uint32_t step = StepAt();
        Store16(step, to.part);
        Store16(step + 2, to.piece);
        Store16(step + 4, to.flags);
        Store16(step + 8, to.kind);
        Store16(step + 10, to.owner);
        Store32(step + 12, to.which);
        Store16(step + 28, to.movesWith);
        Store16(step + 30, kNone);
        Store8(step + 44, to.isNarrow ? 1 : 0);
        Store8(step + 45, to.isNarrowAllowed ? 1 : 0);
        ++count;
    };
    const auto IsNarrow = [](uint32_t edge) { return (Load16(edge + 4) & ground_edge_flags::kThreshold) != 0; };

    // An edge that was cut in two: to the piece on the other side of the whole one
    const auto AddIntersection = [&](uint32_t link) {
        const uint32_t which = Load32(LinkAt(link) + 4), edge = Load32(ground + kEdges) + which * 16;
        const uint32_t next = Load16(edge + (Load16(edge + 14) == piece ? 12 : 14));
        if (next == kNoIndex)
            return;
        StoreEdge(StepAt(), ground, edge);
        AddStep({part, next, FlagsOf(next), kNone, part, which, movesWith, IsNarrow(edge), true});
    };

    // A jump, if the actor can jump that high
    const auto AddJump = [&](uint32_t link) {
        constexpr uint32_t kIsOnOneThing = 1 << 0, kIsAtPoint = 1 << 1, kNeedsPermission = 1 << 3;  // names unconfirmed
        const uint32_t at = LinkAt(link), corner = Load16(at + 6), flags = Load32(at + 12);
        const uint32_t heights = uint32_t(int32_t(int8_t(flags >> way_links::kHeightsShift)));
        if (Load8(search + kAnyHeight) == 0 && int32_t(heights & Load32(search + kHeights)) <= 0)
            return;
        const bool canVault = (Load32(search + kKinds) & 1 << way_links::kVault) != 0;
        if (Load16(at + 12) == kNoIndex || ((flags & way_links::kIsVault) != 0 && !canVault))
            return;
        if (Load8(search + 74) == 0 && (flags & kNeedsPermission) != 0)
            return;
        const uint32_t endNumber = frame.Address(4), endAt = frame.Address(16), start = frame.Address(32), end = frame.Address(48);
        const bool isFound = True(Call(ctx, base, path_step_describe, part, at + 4, from + 24, start, end, endAt, endNumber));
        const uint32_t endMovesWith = Load16(endNumber);
        if (!isFound)
            return;
        if ((flags & kIsOnOneThing) == 0 && Signed16(Load32(at + 16)) != Signed16(endMovesWith))
        {
            // It leads from one moving thing to another: is it possible as they stand now, with one of the heights up to that of the link?
            const uint32_t ownPlace = frame.Address(80), endPlace = frame.Address(64);
            Call(ctx, base, object_marker_point_get, Signed16(Load32(at + 16)), Load32(ground + kCorners) + corner * 12, ownPlace);
            Call(ctx, base, object_marker_point_get, endMovesWith, start, endPlace);
            const auto IsPossible = [&] {
                for (uint32_t height = 0; height < way_links::kHeightCount; ++height)
                {
                    if ((Load32(search + kHeights) & 1u << height) != 0 && True(Call(ctx, base, path_jump_is_possible, ownPlace, 0u, endPlace, 0u,
                        height)))
                        return true;
                    if ((uint32_t(int32_t(int8_t(Load32(at + 12) >> way_links::kHeightsShift))) & 1u << height) != 0)
                        return false;
                }
                return false;
            };
            if (!IsPossible())
                return;
        }
        // Where it ends is walkable for a jump, whatever the flags there say
        const uint32_t flagsThere = Load16(Load32(Ground(Load16(endAt)) + 4) + Signed16(Load16(endAt + 2)) * 8) | ground_flags::kWalkable,
            step = StepAt();
        Copy(step + 16, start, 12);
        if ((Load32(at + 12) & kIsAtPoint) != 0)
            Copy(step + 32, kZeroPlace, 12);
        else
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(step + 32 + i, Single(LoadFloat(end + i) - LoadFloat(start + i)));
        AddStep({Load16(endAt), Load16(endAt + 2), flagsThere, Load16(at), part, link, endMovesWith, true, true});
    };

    // A link that begins at a single corner: there is no line over which it goes
    const auto AddAtCorner = [&](uint32_t link, uint32_t corner, uint32_t withNumber) {
        const uint32_t at = LinkAt(link), next = Load16(at + 6), step = StepAt();
        Copy(step + 16, Load32(ground + kCorners) + corner * 12, 12);
        Copy(step + 32, kZeroPlace, 12);
        AddStep({next == kNoIndex ? kNone : part, next, FlagsOf(next), Load16(at), part, link, withNumber, true, true});
    };

    // A wall where the actor can pull itself up, if it can do that at this height
    const auto AddHoist = [&](uint32_t link) {
        const uint32_t at = LinkAt(link), can = Load32(search + kAbilities), flags = Load32(at + 12);
        const bool canStep = (can & way_links::kCanHoistStep) != 0 && (flags & 1) != 0;
        const bool canCrouch = (can & way_links::kCanHoistCrouch) != 0 && (flags & 2) != 0;
        const bool canStand = (can & way_links::kCanHoistStand) != 0 && (flags & 4) != 0;
        if (Load16(at + 6) != kNoIndex && (canStep || canCrouch || canStand))
            AddAtCorner(link, Load16(at + 10), movesWith);
    };

    // Into another part of the level
    const auto AddSeam = [&](uint32_t link) {
        const uint32_t otherPart = frame.Address(2), otherEdge = frame.Address(20), otherPiece = frame.Address(24);
        Store16(otherPart, kNone);
        Store32(otherEdge, kNone);
        Store32(otherPiece, kNone);
        if (!True(Call(ctx, base, structure_bsp_find_connected_portal, part, link, otherPart, otherEdge, otherPiece)))
            return;
        const uint32_t which = Load32(otherEdge), next = Load32(otherPiece), nextPart = Load16(otherPart);
        if (nextPart == kNoIndex || which == kNone || which == kNoIndex || next == kNone || next == kNoIndex)
            return;
        const uint32_t other = Ground(nextPart), edge = Load32(other + kEdges) + which * 16;
        const bool isNone = (next & 0xFFFF) == kNoIndex;
        StoreEdge(StepAt(), other, edge);
        AddStep({isNone ? kNone : nextPart, isNone ? kNone : next, Load16(Load32(other + 4) + Signed16(next) * 8), kNone, nextPart, which, movesWith,
            false, false});
    };

    // First the links of this piece, but only those of the kinds that this search uses
    if (int32_t(Load32(ground + kLinkCount)) > 0)
        for (int32_t link = Short(here + 2); link != -1 && count < kMost; link = Short(LinkAt(uint32_t(link)) + way_links::kNext))
        {
            const uint32_t kind = Load16(LinkAt(uint32_t(link)));
            if (kind > way_links::kSeam || (Load32(search + kKinds) & ShiftBit(kind)) == 0)
                continue;
            switch (kind)
            {
            case way_links::kIntersection: AddIntersection(uint32_t(link)); break;
            case way_links::kJump:
            case way_links::kWallJump: AddJump(uint32_t(link)); break;
            case way_links::kHoist: AddHoist(uint32_t(link)); break;
            case way_links::kRail:
                if (Load16(LinkAt(uint32_t(link)) + 6) != kNoIndex && Load16(LinkAt(uint32_t(link)) + 4) != kNoIndex)
                    AddAtCorner(uint32_t(link), Load16(LinkAt(uint32_t(link)) + 4), kNone);
                break;
            case way_links::kSeam: AddSeam(uint32_t(link)); break;
            default: break;
            }
        }
    // No room for the edges
    if (count >= kMost)
        return uint32_t(count);

    // Then the edges all around the piece. Not from one that is neither walkable nor drawn by the makers, if there was a link
    const uint32_t first = Load32(here + 4);
    const bool isUsable = (Load16(here) & (ground_flags::kWalkable | ground_flags::kUser)) != 0;
    if ((!isUsable && (count != 0 || Load16(from + 2) != kNoIndex)) || first == kNone)
        return uint32_t(count);
    const auto IsLevel = [](uint32_t flags) { return (flags & (ground_flags::kFloor | ground_flags::kStep)) != 0; };
    const bool climbs = (Load32(search + kKinds) & 1 << way_links::kClimb) != 0, isOnWall = !IsLevel(Load16(here));
    uint32_t which = first;
    do
    {
        // What lies on the other side? A door in between has to be open
        const uint32_t edge = Load32(ground + kEdges) + which * 16;
        const bool isSecondSide = Load16(edge + 14) == piece;
        const uint32_t next = Load16(edge + (isSecondSide ? 12 : 14));
        if (next != kNoIndex && (Load16(edge + 6) == kNoIndex || True(Call(ctx, base, path_machine_reference_open, ground, which))))
        {
            uint32_t flags = FlagsOf(next);
            if (climbs)
            {
                // For somebody who climbs, only this counts: from wall to wall, or from floor to floor
                const bool isNextWall = (flags & ground_flags::kUser) != 0 && !IsLevel(flags);
                flags = isNextWall == isOnWall ? flags | ground_flags::kWalkable : flags & ~ground_flags::kWalkable;
            }
            StoreEdge(StepAt(), ground, edge);
            AddStep({part, next, flags, kNone, part, which, movesWith, IsNarrow(edge), false});
        }
        if (count == kMost)
            break;
        // On to the next edge around the piece, until it is the first one again
        which = Load16(edge + (isSecondSide ? 10 : 8));
    } while (which != Load32(here + 4));
    return uint32_t(count);
})

// Makes room for new actors: lets actors go that nobody needs, the least important ones first, until there are five free places.
//   In:  r3 the actor that must stay, or -1, f1 handed on for the last round
//   Out: r3 = 1 if it found some
// (name unconfirmed)
H3_REPLACE_INT(82553C58, actors_make_room, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kEnough = 5;
    const uint32_t keep = ctx.r3.u32, now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const double how = ctx.f1.f64;
    GuestFrame frame(ctx, base, 160);
    const uint32_t search = frame.Address(16);  // {.., +4 the list, +8 and +12 the last one, +16 (byte) also the hidden ones, +20 this one}
    // It was tried in this tick already
    if (int32_t(Load32(TlsSlot(ctx, tls::kAiGlobals) + 1016)) >= int32_t(now))
        return 0;
    const auto Begin = [&](uint32_t alsoHidden) {
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
            return;
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store8(search + 16, alsoHidden);
        Store32(search + 4, TlsSlot(ctx, kActors));
    };
    const auto IsImportant = [&](uint32_t actor) {
        // It is in a part of the level that is in use
        const uint32_t team = uint32_t(int32_t(int8_t(Load8(actor + 880))));
        return team <= 15 && (1u << team & Load32(kActiveParts)) != 0;
    };
    const auto IsOld = [&](uint32_t actor) { return int32_t(now - Load32(actor + 76)) > int32_t(FifteenSeconds(ctx)); };
    int32_t count = 0;
    const auto LetGo = [&](double value) {
        ctx.f1.f64 = value;
        count = int16_t(Call(ctx, base, actor_forget_old_targets, Load32(search + 20)) + uint32_t(count));
    };
    const double zero = LoadFloat(kZero);
    // Those that aren't important and weren't seen for 15 seconds; then those that are only one of the two; then all that aren't hidden
    Begin(0);
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, search))
        if (Load8(actor + 9) == 0 && !IsImportant(actor) && IsOld(actor))
            LetGo(zero);
    if (count < kEnough)
    {
        Begin(0);
        while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, search))
            if (Load8(actor + 9) == 0 && (!IsImportant(actor) || IsOld(actor)))
                LetGo(zero);
    }
    if (count < kEnough)
    {
        Begin(0);
        while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, search))
            if (Load8(actor + 9) == 0)
                LetGo(zero);
    }
    // At last any of them
    if (count < kEnough)
    {
        Begin(1);
        while (count < kEnough && Call(ctx, base, ai_iterator_next_marked, search) != 0)
            if (Load32(search + 20) != keep)
                LetGo(how);
    }
    return count > 0 ? 1 : 0;
})

// Lets a clump forget the targets that matter least, and sets how much one must matter from now on.
//   In:  r3 the clump {+28 its first target, +44 and +48 how much the lost and the kept ones matter, +56 (2 bytes) time}
//   Out: r3 = how many it forgot
// (name unconfirmed)
H3_REPLACE_INT(82556C08, clump_forget_least_targets, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMore = 0x8203385C, kMost = 0x820397E8;  // .2 and 7
    const uint32_t clump = TlsElement(ctx, tls::kClumps, ctx.r3.u32, kClumpSize);
    GuestFrame frame(ctx, base, 64);
    const double limit = Single(LoadFloat(clump + 48) + LoadFloat(kMore));
    double least = LoadFloat(kMost);
    uint32_t count = 0;
    for (uint32_t target = Load32(clump + 28); target != kNone;)
    {
        const uint32_t data = TlsElement(ctx, kTargets, target, kTargetSize), handle = target;
        const double value = LoadFloat(data + 12);
        target = Load32(data + 28);
        // It stays. The least of those that stay is the new limit
        if (value > limit)
        {
            if (value < least)
                least = value;
            continue;
        }
        Call(ctx, base, actor_clump_delete_prop, clump, handle);
        count = Extended(count + 1);
    }
    StoreFloat(clump + 48, least);
    StoreFloat(clump + 44, limit);
    Store16(clump + 56, FifteenSeconds(ctx));
    return count;
})

// A clump gets a new target, with what is already known of it.
//   In:  r3 the clump, r4 what it is, f1 how much it matters, r6 handed on, r7 what is known {196 bytes}, or 0
//   Out: r3 = the target, or -1
// (name unconfirmed)
H3_REPLACE_INT(82557088, clump_add_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t clump = ctx.r3.u32, what = ctx.r4.u32, how = ctx.r6.u32, known = ctx.r7.u32;
    const uint32_t clumpData = TlsElement(ctx, tls::kClumps, clump, kClumpSize);
    const double value = ctx.f1.f64;
    GuestFrame frame(ctx, base, 272);
    const uint32_t copy = frame.Address(0);
    // A copy first, as making room can delete the target that it comes from
    if (known != 0)
        Copy(copy, known, kTargetSize);
    ctx.f1.f64 = value;
    const uint32_t target = Call(ctx, base, actor_clump_new_target, clumpData);
    if (target == kNone)
        return target;
    // Fill it in, and add what was known
    const uint32_t data = TlsElement(ctx, kTargets, target, kTargetSize);
    ctx.f1.f64 = value;
    Call(ctx, base, target_initialize, clump, target, what, 0u, how);
    if (known != 0)
        Call(ctx, base, target_merge, data, copy);
    return target;
})

// Which target of a clump is this object, or the swarm that this small creature belongs to?
//   In:  r3 the clump, r4 the object
//   Out: r3 = the target, or -1
// (name unconfirmed)
H3_REPLACE_INT(82557A88, clump_find_target_of_object, {
    constexpr uint32_t kCreature = 11;
    const uint32_t object = ctx.r4.u32, objectData = Data(ctx, object);
    // A small creature isn't a target of its own; its swarm is
    const uint32_t swarm = Load8(objectData + 154) == kCreature && Load32(objectData + 368) == 0 ? NextInGroup(objectData) : kNone;
    for (uint32_t target = Load32(TlsElement(ctx, tls::kClumps, ctx.r3.u32, kClumpSize) + 28); target != kNone;)
    {
        const uint32_t data = TlsElement(ctx, kTargets, target, kTargetSize);
        // It is this one, or the swarm of this one
        if (Load32(data + 8) == object || (Load8(data + 42) != 0 && swarm != kNone && swarm == Load32(data + 36)))
            return target;
        target = Load32(data + 28);
    }
    return kNone;
})

// May one more actor of a clump go and attack? Not if enough of them do already.
//   In:  r3 the clump {+32 its first actor, +36 (byte) there are limits}, r4 the actor, r5 its target, or -1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82557C60, clump_actor_may_attack, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSeventyPercent = 0x820226CC, kThirtyPercent = 0x82022518, kNoLimit = 0x7FFF;
    const uint32_t actor = ctx.r4.u32, target = ctx.r5.u32, clump = TlsElement(ctx, tls::kClumps, ctx.r3.u32, kClumpSize);
    const uint32_t data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 144);
    if (Load8(clump + 36) == 0)
        return 1;
    const uint32_t limits = Call(ctx, base, actor_get_charge_limits, actor);
    const int32_t most = int16_t(limits != 0 ? Load16(limits + 2) : kNoLimit), usual = limits != 0 ? Short(limits + 4) : 0;
    double distance = LoadFloat(kLargest);
    uint32_t place = 0;
    if (target != kNone)
    {
        place = Call(ctx, base, prop_reference_get_state, Load32(data + 1196)) + 4;
        distance = DistanceSquared(data, place);
    }
    // Counts the actors of the clump: all, those that attack, those that have a weapon for it, those nearer to the target
    int32_t all = 0;
    int32_t attacking = 0;
    int32_t armed = 0;
    int32_t nearer = 0;
    for (uint32_t member = Load32(clump + 32); member != kNone;)
    {
        const uint32_t memberData = Actor(ctx, member), handle = member;
        ++all;
        member = Load32(memberData + 112);
        if (Load8(memberData + 834) != 0 && ++attacking >= most)
            break;
        if (!True(Call(ctx, base, actor_has_weapon_that_shoots, handle)))
            ++armed;
        if (place != 0 && handle != actor && distance > DistanceSquared(memberData, place))
            ++nearer;
    }
    // It is the nearest one, and it isn't their full number yet
    if (attacking < usual && nearer == 0)
        return 1;
    if (attacking >= most)
        return 0;
    // Everybody else attacks already
    if (all - attacking == 1)
        return 1;
    // More than usual: by chance, if few are nearer, or if this one has a weapon and few others have one
    const double few = Single(Single(double(all)) * LoadFloat(kThirtyPercent));
    const auto ByChance = [&]() -> uint32_t {
        return NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < LoadFloat(kSeventyPercent) ? 1 : 0;
    };
    if (Single(double(nearer)) < few)
        return ByChance();
    if (True(Call(ctx, base, actor_has_weapon_that_shoots, actor)) || Single(double(armed)) >= few)
        return 0;
    return ByChance();
})

// Finds a free one of the four places for reservations of an actor; if there is none, the one that matters least is given up.
//   In:  r3 the actor {+648 four times {2 bytes, which one (2 bytes), +4 state, +8 of which list}}, r4 (2 bytes) how much the new one
//        matters
//   Out: r3 (2 bytes) = which, or -1
// (name unconfirmed)
H3_REPLACE_INT(82558C80, actor_get_free_reservation, {
    constexpr uint32_t kTaken = 1;
    const uint32_t reservations = Actor(ctx, ctx.r3.u32) + 648;
    const int32_t value = ctx.r4.s16;
    GuestFrame frame(ctx, base, 48);
    int32_t least = 8;
    uint32_t worst = kNone;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t entry = reservations + i * 16, list = Load32(entry + 8);
        // This place is free
        if (Load16(entry) == 0xFFFF || list == kNone)
            return i;
        const int32_t matters = Short(TlsElement(ctx, tls::kJointStates, list, kReservationSize) + uint32_t(Short(entry + 2)) * 12 + 10);
        // Otherwise remember which one matters least
        if (matters < least)
        {
            least = matters;
            worst = i;
        }
    }
    // All of them matter more than the new one
    if (least >= value || worst == kNone)
        return kNone;
    if (Load32(reservations + worst * 16 + 4) == kTaken)
        Call(ctx, base, reservation_leave, reservations + worst * 16);
    return worst;
})

// Closes a place of a list of reservations: the actor that has it must leave it.
//   In:  r3 the list, r4 (2 bytes) which place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82559218, reservation_close, {
    constexpr uint32_t kTaken = 1, kClosed = 2;
    const uint32_t list = ctx.r3.u32, place = TlsElement(ctx, tls::kJointStates, list, kReservationSize) + Extended(ctx.r4.u32) * 12 + 4;
    GuestFrame frame(ctx, base, 16);
    // Somebody has it: find where the actor has noted that
    if (Load16(place + 4) == 0)
    {
        const uint32_t actor = Actor(ctx, Load32(place));
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t entry = actor + 648 + i * 16;
            if (Load16(entry) == 0xFFFF || Load32(entry + 8) != list)
                continue;
            if (Load32(entry + 4) == kTaken)
                Call(ctx, base, reservation_leave, entry);
            break;
        }
    }
    Store16(place + 4, kClosed);
    return ctx.r3.u32;  // whatever the last function left
})

// Closes places of a list of reservations, the ones with the smallest value first, until only so many are left.
//   In:  r3 the list {places, 12 bytes each: {+4 whose, +8 (2 bytes) state, +12 value}, +126 (2 bytes) how many}, r5 (2 bytes) how many may
//        stay
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82559548, reservations_reduce, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWaits = 3;
    const uint32_t list = ctx.r3.u32, data = TlsElement(ctx, tls::kJointStates, list, kReservationSize);
    const int32_t most = ctx.r5.s16;
    GuestFrame frame(ctx, base, 48);
    for (int32_t count = Short(data + 126); count > most; count = int16_t(count - 1))
    {
        double least = LoadFloat(kLargest);
        uint32_t worst = kNone;
        for (uint32_t i = 1; i < 10; ++i)
        {
            const uint32_t place = data + i * 12;
            // Only places that somebody waits for can be closed
            if (Load32(place + 4) == kNone || Load16(place + 8) != kWaits || !(LoadFloat(place + 12) < least))
                continue;
            least = LoadFloat(place + 12);
            worst = i;
        }
        if (worst == kNone)
            break;
        Call(ctx, base, reservation_close, list, worst);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Makes places for cover behind an object that can move: in two circles around it, in eight directions each, wherever there is ground to
// stand on.
//   In:  r3 the object
//   Out: r3 = the cover {+8 (2 bytes) how many places, +12 the middle, +24 (2 bytes) which, +52 piece of ground, +64 one bit for each
//        place, +68 the places, 40 bytes each, +1348 (2 bytes each)}, or -1
// (name unconfirmed)
H3_REPLACE_INT(825598B8, moving_cover_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCoverSize = 1412, kLittle = 0x82022DBC, kOneFifth = 0x820022E8, kSideways = 0x8203AACC;
    constexpr uint32_t kEighth = 0x82029244, kSixteenth = 0x82000A00, kQuarter = 0x82000A90;  // parts of a circle
    constexpr uint32_t kIsMade = 0x40, kUsualRadius = 1 << 4;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 480);
    const uint32_t cover = Call(ctx, base, moving_cover_new, object, 0u);
    if (cover == kNone)
        return cover;
    const uint32_t data = TlsElement(ctx, tls::kDynamicFiringPoints, cover, kCoverSize), objectData = Data(ctx, object), middle = data + 12;
    const uint32_t tag = TagData(Load32(objectData)), piece = Load32(data + 52);
    const double half = LoadFloat(kHalf), zero = LoadFloat(kZero), one = LoadFloat(kOne);
    double radius = LoadFloat(objectData + 44);
    // Some objects say that a fixed radius is to be used instead of their own size
    if (int32_t(Load32(tag + 160)) > 0 && (Load32(Load32(tag + 164)) & kUsualRadius) != 0)
        radius = half;
    // The inner circle is a fifth larger than the object, the outer one larger by one more radius
    const double inner = radius * std::bit_cast<double>(Load64(kOneFifth));
    const uint32_t groundAt = frame.Address(0), given = frame.Address(8), way = frame.Address(24), objectGround = frame.Address(36);
    const uint32_t areaAt = frame.Address(40), above = frame.Address(48), test = frame.Address(80), hit = frame.Address(128);
    for (int32_t circle = 0; circle < 2; ++circle)
    {
        const double turned = Single(double(circle) * LoadFloat(kSixteenth));
        const double distance = Single(Single(double(circle) * radius) + inner);
        for (int32_t direction = 0; direction < 8; ++direction)
        {
            // The direction is turned about the upright axis
            Copy(way, kSideways, 12);
            const double angle = Single(double(direction) * LoadFloat(kEighth) + turned);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            const double sine = Single(ctx.f1.f64), x = LoadFloat(way), y = LoadFloat(way + 4), z = LoadFloat(way + 8);
            const double x0 = Single(x * zero), y0 = Single(y * zero), z0 = Single(z * zero);
            const double along = Single(Single(Single(x0 + y0) + z) * Single(one - cosine)), along0 = Single(along * zero);
            const double newZ = Single(-(Single(x0 - y0) * sine - Single(z * cosine + along)));
            const double newY = Single(-(Single(z0 - x) * sine - Single(y * cosine + along0)));
            const double newX = Single(-(Single(y - z0) * sine - Single(x * cosine + along0)));
            StoreFloat(way + 8, newZ);
            StoreFloat(way + 4, newY);
            StoreFloat(way, newX);
            // How far can one go over the ground in this direction?
            ctx.f1.f64 = distance;
            if (True(Call(ctx, base, ai_sector_path_test, middle, piece, Load32(kUsualPathSettings), way, 0u, 0u, test))
                || Load8(test) != 0) continue;
            const double free = LoadFloat(test + 24);
            const uint32_t on = Load32(objectData + 28);
            Store16(test + 80, kNone);
            Store32(objectGround, on);
            StoreFloat(given, Single(newX * free + LoadFloat(middle)));
            StoreFloat(given + 4, Single(newY * free + LoadFloat(middle + 4)));
            StoreFloat(given + 8, Single(Single(newZ * free + LoadFloat(middle + 8)) + half));
            const uint32_t place = data + 68 + uint32_t(Short(data + 8)) * 40;
            if (!True(Call(ctx, base, object_marker_point_get, Load16(data + 24), given, above)))
                Copy(above, given, 12);
            // The ground below it
            ctx.f1.f64 = half;
            const uint32_t ground = Call(ctx, base, ground_find_along, above, kUpwards, place, hit);
            Store16(place + 22, kNone);
            Store32(place + 24, ground);
            Copy(given, hit + 8, 8);
            StoreFloat(given + 8, Single(LoadFloat(hit + 16) + LoadFloat(kLittle)));
            // It must be in the same part of the map as the object
            const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, given, areaAt);
            if (leaf == kNone)
                Store16(groundAt, kNone);
            else
            {
                const uint32_t area = Load32(Load32(kScenario) + 24) + Load32(areaAt) * 108;
                Store8(groundAt + 2, Load32(areaAt));
                Store8(groundAt + 3, Load8(Load32(TagData(Load32(area + 12)) + 52) + leaf));
                Store16(groundAt, Load16(groundAt + 2));
            }
            const uint32_t part = Load8(groundAt);
            if (part == 0xFF || Load8(objectGround) != part)
                continue;
            // Here is a place: note it and turn on its bit
            StoreFloat(place + 28, zero);
            Store16(place + 20, kNone);
            StoreFloat(place + 32, LoadFloat(kQuarter));
            Store16(place + 22, Load8(groundAt + 1));
            Store16(place + 16, Load16(place + 16) | kIsMade);
            const int32_t which = Short(data + 8);
            Store16(data + 1348 + uint32_t(which) * 2, 0);
            const uint32_t word = data + 64 + uint32_t(which >> 5) * 4;
            Store32(word, Load32(word) | 1u << (which & 31));
            Store16(data + 8, Load16(data + 8) + 1u);
        }
    }
    return cover;
})

// Finds the room that a flock takes up: the smallest and the largest coordinates of its creatures.
//   In:  r3 the flock {+8 its first creature, +52 where to put the room: x from, x to, y from, ..}
//   Out: r3 stays the same
// (name unconfirmed)
H3_REPLACE_INT(8255BD38, flock_find_bounds, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kInFlock = 1;
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, ctx.r3.u32, kFlockSize);
    const double largest = LoadFloat(kLargest), smallest = LoadFloat(kSmallest);
    double least[3] = { largest, largest, largest };
    double most[3] = { smallest, smallest, smallest };
    for (uint32_t creature = Load32(flock + 8); creature != kNone;)
    {
        const uint32_t data = Data(ctx, creature);
        creature = Load32(data + 368) == kInFlock ? NextInGroup(data) : kNone;
        if (Load32(data + 16) != kNone)  // it hangs on something
            continue;
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double value = LoadFloat(data + 84 + i * 4);
            // Does it lie outside of the room so far? Then the room grows
            if (least[i] > value)
                least[i] = value;
            if (!(most[i] > value))
                most[i] = value;
        }
    }
    for (uint32_t i = 0; i < 3; ++i)
    {
        StoreFloat(flock + 52 + i * 8, least[i]);
        StoreFloat(flock + 56 + i * 8, most[i]);
    }
    return ctx.r3.u32;
})

// Is a point in the box of the map that a flock must stay in?
//   In:  r3 the flock, r4 the point, f1 how much larger the box is taken
//   Out: r3 = 1 or 0; 0 too if the flock has no box
// (name unconfirmed)
H3_REPLACE_INT(8255DF98, flock_box_contains, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = ctx.r4.u32, scenario = Load32(kScenario);
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, ctx.r3.u32, kFlockSize);
    const double more = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    const uint32_t matrix = frame.Address(0);  // {size, three directions, place}
    const int32_t which = Short(Load32(scenario + 1552) + uint32_t(Short(flock + 2)) * 72 + 8);
    if (which < 0 || which >= int32_t(Load32(scenario + 608)))
        return 0;
    const uint32_t box = Load32(scenario + 612) + uint32_t(which) * 68;
    if (!True(Call(ctx, base, attachment_get_world_matrix, box, matrix)))
        return 0;
    const double x = Single(LoadFloat(point) - LoadFloat(matrix + 40)), y = Single(LoadFloat(point + 4) - LoadFloat(matrix + 44));
    const double z = Single(LoadFloat(point + 8) - LoadFloat(matrix + 48));
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t axis = matrix + 4 + i * 12;
        // How far along this direction of the box is the point? It begins at 0 and ends at the box's size
        const double yz = Single(LoadFloat(axis + 8) * z + Single(LoadFloat(axis + 4) * y));
        const double along = Single(LoadFloat(axis) * x + yz);
        if (along < -more || along > Single(LoadFloat(box + 48 + i * 4) + more))
            return 0;
    }
    return 1;
})

// Does an actor have a firing point near a place, one from which the place can be seen if the actor cares about that?
//   In:  r3 the actor, r4 the place, f1 how near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825618E8, actor_has_firing_position_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHigher = 0x82022DBC;  // 0.1: .1
    constexpr int32_t kFollowsOrder = 3;
    const uint32_t actor = ctx.r3.u32, place = ctx.r4.u32, data = Actor(ctx, actor);
    const double radius = ctx.f1.f64;
    GuestFrame frame(ctx, base, 176);
    const uint32_t memoryAt = frame.Address(0), from = frame.Address(8), to = frame.Address(24), search = frame.Address(48);
    if (Load32(data + 48) == kNone)
        return 0;
    // The search needs much memory, which it borrows. What it takes into account: form, role, movement
    Store32(memoryAt, Call(ctx, base, shared_buffer_take));
    const uint32_t form = Call(ctx, base, actor_get_target_morph_form, actor), followsOrder = Short(data + 1448) == kFollowsOrder ? 1 : 0;
    const uint32_t movement = Call(ctx, base, actor_mobility_get, actor), role = Call(ctx, base, actor_get_squad_role_value, actor);
    Call(ctx, base, firing_places_begin, search, Extended(Load32(data + 48)), role, movement, followsOrder, form);
    bool isFound = false;
    while (!isFound && int16_t(Call(ctx, base, ai_group_iterator_next, search)) != -1)
    {
        // A group of points in an area of the map
        const uint32_t area = Load32(Load32(kScenario) + 924) + uint32_t(Load16(search + 10)) * 64;
        const uint32_t group = Load32(area + 56) + uint32_t(Short(search + 4)) * 108;
        for (int32_t i = Short(group + 56); i < Short(group + 58) + Short(group + 56) && !isFound; i = int16_t(i + 1))
        {
            if (i < 0 || i >= int32_t(Load32(area + 40)))
                continue;
            const uint32_t point = Load32(area + 44) + uint32_t(i) * 40;
            Call(ctx, base, ai_point_distance_squared, place, point);
            // Too far away
            if (!(ctx.f1.f64 < Single(radius * radius)))
                continue;
            if (Load8(data + 825) == 0)
            {
                isFound = true;
                break;
            }
            Call(ctx, base, ai_point_get_world_position, place, from);
            StoreFloat(from + 8, Single(LoadFloat(from + 8) + LoadFloat(kHigher)));
            const uint32_t unit = Load32(data + 20);
            Call(ctx, base, ai_point_get_world_position, point, to);
            isFound = True(Call(ctx, base, way_is_free_of_obstacles, from, to, unit, kNone));
        }
    }
    Call(ctx, base, shared_buffer_release, memoryAt);
    return isFound ? 1 : 0;
})

// What a clump says when what it does about a target changes.
//   In:  r3 the clump {+84 what it does}, r4 the target, r5 somebody has said something already, r6 what happened, 1 to 6, r7 where to put
//        the number of the line, or 0, r8 where to put what the clump does from now on, or 0
//   Out: r3 (byte) = 1 if there is something to say
// (name unconfirmed)
H3_REPLACE_INT(82564A18, clump_choose_line_for_change, {
    const uint32_t clump = ctx.r3.u32, target = ctx.r4.u32, hasSpoken = ctx.r5.u32, what = ctx.r6.u32, lineAt = ctx.r7.u32;
    const uint32_t nextAt = ctx.r8.u32, now = Load32(TlsElement(ctx, tls::kClumps, clump, kClumpSize) + 84);
    GuestFrame frame(ctx, base, 48);
    uint32_t next = 0;
    bool isPossible = false;
    // Does what has happened fit what the clump does now, and what does it do then? (What the numbers from 1 to 6 stand for isn't known)
    switch (what)
    {
    case 1:
        isPossible = now != 1 && now != 2;
        next = 1;
        break;
    case 2:
        isPossible = now == 1 || now == 2 || now == 4 || now == 5;
        next = now == 1 ? 2 : 0;
        break;
    case 3:
        isPossible = now == 3;
        next = 4;
        break;
    case 4:
        isPossible = now == 4;
        next = 5;
        break;
    case 5:
        // This always fits
        isPossible = true;
        next = now == 3 ? 0 : 3;
        break;
    case 6:
        isPossible = now != 6;
        next = 6;
        break;
    default: break;
    }
    if (!isPossible)
        return 0;
    // Is there a line for it? Only then the clump goes on to the next number
    const uint32_t hasLine = Call(ctx, base, clump_choose_line_about_target, clump, target, what, hasSpoken, lineAt);
    // The caller may want to know it
    if (True(hasLine) && nextAt != 0)
        Store32(nextAt, next);
    return hasLine;
})
