// Four functions that go on with something in each tick: how two bodies touch, pieces of broken glass, the players; and one that measures
// a way that an actor has found.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A7860, game_is_network_client);  // game_globals_type_is_4
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(82118080, player_update_hints);
H3_GAME_FUNCTION(8211D918, points_test_line);
H3_GAME_FUNCTION(82122B60, object_is_stuck);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(821A9F50, main_request_zone_set_load);  // switch_zone_set
H3_GAME_FUNCTION(821A9FD8, main_request_zone_set_change);  // prepare_to_switch_to_zone_set
H3_GAME_FUNCTION(821BE390, physics_add_level_shapes);
H3_GAME_FUNCTION(821D9AA0, player_get_place_and_heading);
H3_GAME_FUNCTION(821DC410, users_any_signed);
H3_GAME_FUNCTION(821DC448, scenario_find_zone_switch);
H3_GAME_FUNCTION(821DC728, player_touch_near_objects);
H3_GAME_FUNCTION(821DEBE8, player_update_camouflage);
H3_GAME_FUNCTION(82223E98, training_update_users);
H3_GAME_FUNCTION(82229E70, breakable_surfaces_collect_connected);
H3_GAME_FUNCTION(8222AFB0, effect_start_first_waiting);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82234360, effect_start_at_broken_glass);
H3_GAME_FUNCTION(822490D8, impact_kind_get);
H3_GAME_FUNCTION(82249E28, timed_value_raise);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(82552C50, segment_closest_point);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
    double Clamp(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }
    // Goes through a data array with sub_82084740: {array, handle, index}
    template <typename Body>
    void ForEach(PPCContext& ctx, uint8_t* base, uint32_t iterator, uint32_t array, const Body& body)
    {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, TlsSlot(ctx, array));
        for (uint32_t i = Call(ctx, base, data_iterator_next, iterator); i != 0; i = Call(ctx, base, data_iterator_next, iterator))
            body(i);
    }
}

// Finds out in which way two bodies touch now: not really, just resting, hitting each other or rolling, or sliding. The sounds and the
// dust depend on it.
//   In:  r3 the impact {.., +4 kind, +16 the way (s8), +17 what kind of thing touches (s8), +18 and +19 yes or no, +24 ticks (s8), +28 how
//        strong, +44 object, +48 the other one, +84 how strong it was, +88 speed, +92 how much it slides, +96 how much it rolls, .., +160
//        size, +165 ticks in which it moved}; r4 its handle; r5 which shape of the object; r6 which shape of the other one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82113FD8, impact_choose_way_of_touching, {
    enum : uint32_t { kNotYet = 0, kRests = 1, kRolls = 2, kSlides = 3 };  // names after what they do: unconfirmed
    constexpr uint32_t kBodySize = 144, kShapeSize = 72, kShapeMoves = 52;
    constexpr uint32_t kImpactSize = 180, kGroupSize = 136;
    constexpr uint32_t kLeastSpeed = 0x82022838;  // 0.05
    const uint32_t impact = ctx.r3.u32, handle = ctx.r4.u32, shape = ctx.r5.u32, otherShape = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t object = Load32(impact + 44), other = Load32(impact + 48);
    const uint32_t thing = uint32_t(int32_t(int8_t(Load8(impact + 17))));
    const auto BodyOf = [&](uint32_t of) { return Load32(Load32(kPhysicsBodies) + 68) + (Load32(Data(ctx, of) + 160) & 0xFFFF) * kBodySize; };
    const uint32_t body = BodyOf(object);
    const double zero = Real(kZero), leastSpeed = Real(kLeastSpeed);

    // From what strength on it is heard, and from what strength on it is as loud as it can be
    uint32_t least = 0x82022518, most = 0x820242D8;  // 0.3 and 2
    const uint32_t kind = Call(ctx, base, impact_kind_get, thing, object, other);
    if (kind == 1)
    {
        least = 0x82022514;  // 0.6
        most = 0x8202A1A4;   // 4
    }
    else if (kind == 2)
    {
        least = kLeastSpeed;
        most = kHalf;
    }
    const double weakest = Real(least), strongest = Real(most);

    // How fast does one move, seen from the other one?
    const auto Difference = [](const Vector& a, const Vector& b) { return Vector{Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; };
    const auto Square = [](const Vector& a) { return Single(a.x * a.x + Single(a.z * a.z + Single(a.y * a.y))); };
    Vector moves = ReadVector(Load32(body + 32) + shape * kShapeSize + kShapeMoves);
    if (other != kNone)
        moves = Difference(moves, ReadVector(Load32(BodyOf(other) + 32) + otherShape * kShapeSize + kShapeMoves));
    Store8(impact + 16, kNone);
    const auto SetWay = [&](uint32_t way) { Store8(impact + 16, way); };

    double strength = zero;
    constexpr uint32_t kLargeSize = 0x82033BC0, kFastSquare = 0x82000A08;  // 0.25, and half of pi squared
    if ((Real(impact + 160) > Real(kLargeSize) || Square(moves) > Real(kFastSquare)) && Real(impact + 84) > weakest)
    {
        // A hit
        const double now = Real(impact + 84);
        SetWay(kNotYet);
        strength = Single(Single((now < strongest ? now : strongest) - weakest) / Single(strongest - weakest));
    }
    else if (Load8(impact + 18) != 0)
    {
        // This one stands for others of its kind on the same body: takes their average
        double rolling = zero, sliding = zero;
        int32_t rollingCount = 0, slidingCount = 0;
        const int32_t count = int32_t(Call(ctx, base, body_count_impacts, body));
        const uint32_t group = TlsElement(ctx, tls::kImpactLists, Load32(body + 16), kGroupSize);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t which = Load32(group + 4 + uint32_t(i) * 4);
            if (which == handle)
                continue;
            const uint32_t one = TlsElement(ctx, tls::kImpacts, which, kImpactSize);
            if (Load8(one + 18) != 0 || Load16(one + 52) != Load16(impact + 52) || Load16(one + 54) != Load16(impact + 54) || Load8(one + 17) == 255)
                continue;
            if (Load8(one + 16) == kRolls)
            {
                ++rollingCount;
                rolling = Single(Real(one + 96) + rolling);
            }
            else if (Load8(one + 16) == kSlides)
            {
                ++slidingCount;
                sliding = Single(Real(one + 92) + sliding);
            }
        }
        if (count > 0)
            ctx.r3.u64 = 0;  // the original counts down in this register, and leaves it so
        if (slidingCount > 0 && slidingCount >= rollingCount)
        {
            SetWay(kSlides);
            StoreFloat(impact + 92, Single(sliding / Single(double(slidingCount))));
        }
        else if (rollingCount > 0)
        {
            SetWay(kRolls);
            StoreFloat(impact + 96, Single(rolling / Single(double(rollingCount))));
        }
        else
            SetWay(kRests);
    }
    else if (Load32(impact + 4) == 3)
        SetWay(Real(impact + 92) > Real(impact + 96) ? kSlides : kRolls);
    else if (Load32(impact + 4) <= 2)
    {
        // Compares how fast it turns or moves with how fast it slides over the ground
        constexpr uint32_t kSeven = 0x820397E8, kEight = 0x82026480, kLess = 0x8202B210, kTiny = 0x8203AA78, kFour = 0x8202A1A4;
        constexpr uint32_t kPerSlide = 0x82058950;  // 0.25316456: 1 / (4 - 0.05)
        const double fastest = Real(thing != kNone ? kSeven : kHalf), ratio = Real(thing != kNone ? kEight : kLess);
        const uint32_t first = frame.Address(0), second = frame.Address(16);
        Call(ctx, base, physics_body_part_get_velocity, body, shape, first);
        if (other != kNone)
            Call(ctx, base, physics_body_part_get_velocity, BodyOf(other), otherShape, second);
        const Vector turns = other != kNone ? Difference(ReadVector(first), ReadVector(second)) : ReadVector(first);
        const double speed = Single(std::sqrt(Square(turns))), slides = Real(impact + 88);
        if (speed > leastSpeed && Load8(impact + 19) == 0 && (slides < Real(kTiny) || Single(speed / slides) > ratio))
        {
            SetWay(kRolls);
            StoreFloat(impact + 96, Single(Single((speed < fastest ? speed : fastest) - leastSpeed) / Single(fastest - leastSpeed)));
        }
        else if (slides > leastSpeed)
        {
            const double four = Real(kFour);
            SetWay(kSlides);
            StoreFloat(impact + 92, Single(Single((slides < four ? slides : four) - leastSpeed) * Real(kPerSlide)));
        }
        else
            SetWay(kRests);
    }

    // The strongest hit counts, until it ends
    const int32_t ticks = int8_t(Load8(impact + 24));
    if (Load8(impact + 16) == kNotYet)
    {
        if (ticks == 0)
            StoreFloat(impact + 28, zero);
        const double before = Real(impact + 28), now = before > strength ? before : strength;
        StoreFloat(impact + 28, now);
        if (ticks == 1)
        {
            ctx.f1.f64 = now;
            Call(ctx, base, timed_value_raise, impact);
        }
        const int32_t next = int8_t(Load8(impact + 24)) + 1;
        Store8(impact + 24, uint32_t(next < 1 ? next : 1));
    }
    else if (ticks != 0)
    {
        ctx.f1.f64 = Real(impact + 28);
        Call(ctx, base, timed_value_raise, impact);
        Store8(impact + 24, 0);
    }
    const int32_t way = int8_t(Load8(impact + 16));
    uint32_t moving = 0;
    if (way == int32_t(kRolls) || way == int32_t(kSlides))
    {
        constexpr int32_t kMostTicks = 126;
        const int32_t next = int8_t(Load8(impact + 165)) + 1;
        moving = uint32_t(next < kMostTicks ? next : kMostTicks);
    }
    Store8(impact + 165, moving);
    return ctx.r3.u32;
})

// Goes on with the pieces of glass that have just been broken: each new one gets its effect and its sound, and after a short time it is
// thrown away.
//   In:  nothing
//   Out: r3 = 0, what the search for the next piece gave
// (name unconfirmed)
H3_REPLACE_INT(82115BF8, breakable_pieces_update, {
    // A piece {.., +4 and +36 .., +1064 .., +1068 its middle, .., +1104 the next one, +1108 which part, +1112 when it broke, +1116 which
    // surface, +1120 which instance (s16), +1122 which BSP (s8), +1123 it has had its effect}
    constexpr uint32_t kPieces = 332, kPieceSize = 1124, kEffectsAreOn = 0x8272F77A;
    constexpr uint32_t kInstanceTable = kStructureTable + 68;
    constexpr uint32_t kLastsFor = 0x8202B10C, kThird = 0x820008D8, kNoTurn = 0x8203AAA8;  // 0.15 seconds
    constexpr uint32_t kLeastStrength = 0x82022838;  // 0.05
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const double one = Real(kOne), half = Real(kHalf);
    const uint32_t clock = TlsSlot(ctx, kGameTime);
    const int32_t lastsFor = objects::TruncateToInt32(Single(Single(double(Short(clock + 4))) * Real(kLastsFor) + half));
    Call(ctx, base, effect_start_first_waiting);
    // Surfaces have changed: the physics has to know their new shape
    if (Load8(TlsSlot(ctx, tls::kBreakableSurfaces) + 2) != 0)
    {
        Call(ctx, base, physics_add_level_shapes, kNone, kNone, kNone, kNone, kNone);
        Store8(TlsSlot(ctx, tls::kBreakableSurfaces) + 2, 0);
    }
    const uint32_t iterator = frame.Address(20), size = frame.Address(0), box = frame.Address(32), place = frame.Address(64);

    // The effect and the sound of a new piece
    const auto Begin = [&](uint32_t piece) {
        if (Load8(kEffectsAreOn) == 0)
            return;
        constexpr uint32_t kBspSize = 108, kInstanceSize = 120, kPartSize = 24, kMaterialSize = 368;
        const int32_t bsp = int8_t(Load8(piece + 1122)), instance = Short(piece + 1120);
        const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + uint32_t(bsp) * kBspSize + 12)),
            slot = TlsSlot(ctx, tls::kThreadIndex);
        uint32_t matrix = 0, shapes;
        double scale = one;
        if (instance == -1)
            shapes = Load32(kStructureTable + (slot * 64 + uint32_t(bsp)) * 4);
        else
        {
            matrix = Load32(structure + 436) + uint32_t(instance) * kInstanceSize;
            scale = Real(matrix);
            shapes = Load32(kInstanceTable + slot * 256 + uint32_t(bsp) * 12) + uint32_t(Short(matrix + 52)) * 184 + 20;
        }
        // Of which material is it?
        const uint32_t part = Load32(piece + 1108), parts = Load32(structure + 40);
        const int32_t which = Short(parts + uint32_t(Short(Load32(shapes + 64) + part * 12 + 4)) * kPartSize + 16);
        const uint32_t globals = Load32(kGameGlobalsTag);
        const uint32_t material = which >= 0 && which < int32_t(Load32(globals + 380)) ? Load32(globals + 384) + uint32_t(which) * kMaterialSize : 0;
        // Its middle is the middle of the box around it
        ctx.f1.f64 = scale;
        Call(ctx, base, breakable_surfaces_collect_connected, piece + 36, box, part, Load32(piece + 1116), piece + 4, size, parts, shapes);
        const uint32_t middle = piece + 1068;
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(middle + i * 4, Single(Single(Real(box + i * 8) + Real(box + i * 8 + 4)) * half));
        if (matrix != 0)
            Call(ctx, base, matrix4x3_transform_point, matrix, middle, middle);
        // Not every material has something that is seen or heard when it breaks
        const uint32_t breaking = Load32(material + 60);
        if (breaking == kNone)
            return;
        const uint32_t tag = TagData(breaking);
        if (const uint32_t effect = Load32(tag + 16); effect != kNone)
        {
            const double strength = Clamp(Single(Real(size) * Real(kThird)), Real(kLeastStrength), one);
            ctx.f1.f64 = one;
            ctx.f2.f64 = strength;
            Call(ctx, base, effect_start_at_broken_glass, effect, Load32(iterator + 4));
        }
        if (const uint32_t sound = Load32(tag + 32); sound != kNone)
        {
            Copy(place, middle, 12);
            Copy(place + 12, kNoTurn, 16);
            Copy(place + 28, kZeroVector, 12);
            Store32(place + 40, Load32(piece + 1064));
            ctx.f1.f64 = one;
            Call(ctx, base, sound_start_at_place, sound, place);
        }
    };
    // Takes a piece out of the list of its surface and deletes it
    const auto End = [&](uint32_t piece) {
        constexpr uint32_t kSurfaceSize = 56;
        const uint32_t surfaces =
            Call(ctx, base, breakable_surface_set_get, uint32_t(int32_t(int8_t(Load8(piece + 1122)))),
                uint32_t(int32_t(Short(piece + 1120))));
        const uint32_t handle = Load32(iterator + 4), surface = surfaces + Load32(piece + 1116) * kSurfaceSize;
        if (surfaces != 0 && surface != 0)
        {
            if (Load32(surface) == handle)
                Store32(surface, Load32(piece + 1104));
            else
                for (uint32_t i = Load32(surface); i != kNone;)
                {
                    const uint32_t before = TlsElement(ctx, tls::kBrokenSurfaces, i, kPieceSize);
                    i = Load32(before + 1104);
                    if (i != handle)
                        continue;
                    Store32(before + 1104, Load32(piece + 1104));
                    break;
                }
        }
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kBrokenSurfaces), handle);
    };
    ForEach(ctx, base, iterator, kPieces, [&](uint32_t piece) {
        if (Load8(piece + 1123) == 0)
        {
            Begin(piece);
            Store8(piece + 1123, 1);
        }
        else if (int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(piece + 1112)) > lastsFor)
            End(piece);
    });
    return 0;
})

// Does for each player what has to be done in every tick: counts down their timers, lets them pick up and use what is near, and begins to
// load the next part of the level when one of them comes to its border.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82117850, players_update_after_game, {
    // A player {.., +4 bits, .., +40 unit, .., +59 to +62 timers, .., +640, +648, +668 timers, +678 and +679 timers}
    constexpr uint32_t kPlayerSize = 880, kControllerSize = 136;
    enum : uint32_t { kFlagFour = 4, kTimerRuns = 0x400, kNeedsEffect = 0x800, kFirstRuns = 0x4000, kSecondRuns = 0x8000 };  // bits of a player
    constexpr uint32_t kIsStuck = 64, kStopsLoading = 0x40000, kTimerChanged = 0x20000000;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const double zero = Real(kZero), half = Real(kHalf);
    uint32_t begins = kNone, ends = kNone, who = kNone;  // where another part of the level begins or ends, and who is there
    Call(ctx, base, training_update_users);
    const uint32_t iterator = frame.Address(52), endsAt = frame.Address(20), beginsAt = frame.Address(24);
    const auto IsClient = [&] { return True(Call(ctx, base, game_is_network_client)); };

    ForEach(ctx, base, iterator, kPlayers, [&](uint32_t player) {
        const uint32_t bitsAt = player + 4;
        const auto Set = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) | bits); };
        const auto Clear = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) & ~bits); };
        const auto Unit = [&] { return Load32(player + 40); };
        // An effect for one who has just come
        if ((Load32(bitsAt) & kNeedsEffect) != 0)
        {
            const uint32_t effect = Load32(Load32(Load32(kGameGlobalsTag) + 348) + 128), unit = Unit();
            if (unit != kNone && effect != kNone)
            {
                const uint32_t effectAt = frame.Address(24);
                Store32(effectAt, effect);
                ctx.f1.f64 = zero;
                ctx.f2.f64 = zero;
                Store32(frame.Address(4), 1);  // the ninth value goes on the stack
                Call(ctx, base, effect_start_at_object, effect, 0u, 0u, unit);
            }
            Clear(kNeedsEffect);
        }

        // Looks once in 16 ticks whether the unit is stuck, and in every tick while it is. After half a second something is done about it
        const uint32_t handle = Load32(iterator + 4), index = uint32_t(int32_t(int16_t(handle)));
        if (Unit() != kNone && !IsClient())
        {
            constexpr uint32_t kMost = 254;
            const uint32_t clock = TlsSlot(ctx, kGameTime);
            uint32_t stuckFor = 0;
            if ((int32_t(Load32(clock + 12) + index) % 16 == 0 || Load8(player + 59) != 0)
                && True(Call(ctx, base, object_is_stuck, Unit()))) stuckFor = Load8(player + 59) + 1u < kMost ? Load8(player + 59) + 1u
                : kMost;
            const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
            Store8(player + 59, stuckFor);
            if (int32_t(stuckFor) > objects::TruncateToInt32(Single(ticksPerSecond * half + half)))
                if (const uint32_t unit = Unit(); unit != kNone)
                {
                    const uint32_t data = Data(ctx, unit);
                    Store32(data + 276, Load32(data + 276) | kIsStuck);
                    Call(ctx, base, object_wake, unit);
                }
        }
        else
            Store8(player + 59, 0);

        if ((Load32(bitsAt) & kFlagFour) != 0 && Unit() != kNone)
        {
            if (!IsClient())
                Clear(kFlagFour);
        }
        else if (const int32_t left = int32_t(Load32(player + 640)); left > 0)
        {
            Store32(player + 640, uint32_t(left - 1));
            if (left == 1)
            {
                // Its time is over: its controllers don't shake any more
                Call(ctx, base, player_rules_changed, index, 128u);
                uint32_t controller = kNone;
                while (handle != kNone && (controller = Call(ctx, base, player_next_user_get, handle, controller)) != kNone)
                {
                    const uint32_t entry = TlsSlot(ctx, tls::kRumble) + controller * kControllerSize;
                    StoreFloat(entry + 128, zero);
                    StoreFloat(entry + 132, zero);
                }
            }
        }
        for (const uint32_t timer : {60u, 61u, 62u})
            if (const int32_t left = int8_t(Load8(player + timer)); left > 0)
                Store8(player + timer, uint32_t(left - 1));
        if (!IsClient())
            if (const int32_t left = Short(player + 668); left > 0)
            {
                Store16(player + 668, uint32_t(left - 1));
                if (left == 1)
                {
                    Clear(kTimerRuns);
                    Call(ctx, base, player_rules_changed, index, 4096u);
                }
            }
        if (Unit() != kNone)
            Call(ctx, base, player_update_camouflage, handle);
        Store32(player + 648, Unit() == kNone ? Load32(player + 648) + 1 : 0);  // for how long it has had no body

        if (const uint32_t unit = Unit(); !IsClient())
        {
            if (unit != kNone)
            {
                if (const uint32_t left = Load8(player + 678); left != 0)
                {
                    Store8(player + 678, left - 1);
                    Set(kFirstRuns);
                }
                else
                    Clear(kFirstRuns);
                if (const uint32_t left = Load8(player + 679); left != 0)
                {
                    Store8(player + 679, left - 1);
                    Set(kSecondRuns);
                }
                else
                    Clear(kSecondRuns);
                Call(ctx, base, object_changed, unit, kTimerChanged);
            }
            else
            {
                Store8(player + 678, 0);
                Clear(kFirstRuns | kSecondRuns);
                Store8(player + 679, 0);
            }
        }

        // Does it come to where another part of the level has to be loaded? Not while it is in something that forbids it
        if (const uint32_t unit = Unit(); unit != kNone)
        {
            uint32_t data = Data(ctx, unit);
            while (Load32(data + 16) != kNone)
                data = Data(ctx, Load32(data + 16));
            const bool mayLoad = (Load32(data + 4) & kStopsLoading) == 0;
            if (!True(Call(ctx, base, users_any_signed)) && mayLoad)
            {
                Store32(beginsAt, kNone);
                Store32(endsAt, kNone);
                // The end of a part is more important than the beginning of one
                if (True(Call(ctx, base, scenario_find_zone_switch, unit, beginsAt, endsAt)) && ends == kNone)
                {
                    if (Load32(endsAt) != kNone)
                    {
                        ends = Load32(endsAt);
                        begins = kNone;
                        who = handle;
                    }
                    else if (begins == kNone && Load32(beginsAt) != kNone)
                    {
                        begins = Load32(beginsAt);
                        who = handle;
                    }
                }
            }
        }
        if (!True(Call(ctx, base, player_is_forge_monitor, handle, 0u, 0u)))
            Call(ctx, base, player_touch_near_objects, handle);
        Call(ctx, base, player_update_hints, handle);
    });

    // Notes who is there and since when {.., +124 it has been asked for, +128 .., +140 .., +152 beginning, +153 end, +154 ticks, +156
    // player, +160 ..}
    const uint32_t switches = Load32(Load32(kScenario) + 636);  // 8 bytes each: .., +2 where the old part is, .., +6 the new one
    const auto Note = [&](uint32_t at, uint32_t which) {
        const uint32_t loading = TlsSlot(ctx, tls::kPlayersGlobals), loaded = Load32(kZoneSet);
        Store8(loading + at, which);
        Store16(loading + 154, 0);
        Store32(loading + 156, who);
        Store32(loading + 160, loaded);
        Call(ctx, base, player_get_place_and_heading, who, loading + 128, loading + 140);
    };
    if (ends != kNone)
    {
        Note(153, ends);
        Call(ctx, base, main_request_zone_set_load, uint32_t(int32_t(Short(switches + ends * 8 + 6))));
        Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 124, 1);
    }
    else if (begins != kNone)
    {
        constexpr uint32_t kZoneSetSize = 36;
        Note(152, begins);
        // In which of the loaded BSPs is this player?
        const uint32_t loading = TlsSlot(ctx, tls::kPlayersGlobals), place = frame.Address(32), loaded = Load32(kActiveParts);
        Copy(place, Data(ctx, Load32(TlsElement(ctx, kPlayers, Load32(loading + 156), kPlayerSize) + 40)) + 32, 12);
        uint32_t isIn = 0;
        for (uint32_t bsp = 0; bsp < 32; ++bsp)
            if ((loaded & ShiftBit(bsp)) != 0 && Call(ctx, base, bsp3d_find_leaf, Call(ctx, base, structure_bsp_get_resources, bsp), 0u,
                place) != kNone) isIn |= ShiftBit(bsp);
        const int32_t zoneSet = Short(switches + begins * 8 + 2);
        const uint32_t bsps = zoneSet == -1 ? 0 : Load32(Load32(Load32(kScenario) + 88) + uint32_t(zoneSet) * kZoneSetSize + 12);
        if ((bsps & isIn) != 0)
        {
            Call(ctx, base, main_request_zone_set_change, uint32_t(zoneSet));
            Store8(loading + 124, 1);
        }
    }
    // Forgets it after 12 ticks
    if (const uint32_t loading = TlsSlot(ctx, tls::kPlayersGlobals); Load32(loading + 156) != kNone)
    {
        constexpr int32_t kRemembersFor = 12;
        const int32_t ticks = int16_t(Short(loading + 154) + 1);
        Store16(loading + 154, uint32_t(ticks));
        if (ticks > kRemembersFor)
        {
            Store8(loading + 152, kNone);
            Store8(loading + 153, kNone);
            Store32(loading + 156, kNone);
            Store32(loading + 160, kNone);
            Store16(loading + 154, 0);
        }
    }
    return ctx.r3.u32;
})

// Measures the way to a point that the search has reached: how long it is, and in which direction it begins.
//   In:  r3 the search {+0 size of the actor, .., +12 where it begins (16 bytes), +28 .., +32 what it shall stay near, .., +72 whether it
//        shall, .., +180 the pieces of ground that it knows, 68 bytes each}; r4 the point; r5 the piece of ground where that is; r6 where
//        to put the length; r7 where to put how near it comes to what it shall stay near, or 0; r8 where to put the direction, or 0
//   Out: r3 (bool) the search has been there
// (name unconfirmed)
H3_REPLACE_INT(8211D450, path_measure, {
    // A piece {+0 the next one on the way, +2 the one before, .., +16 BSP, +18 .., +20 edge, +24 point (16 bytes), +40 length, +44
    // nearness, ..}
    constexpr uint32_t kFirstPiece = 180, kPieceSize = 68, kEdgeSize = 16, kCornerSize = 12, kMargin = 0x8202B128, kFarEnough = 0x82022510;
    const uint32_t search = ctx.r3.u32, point = ctx.r4.u32, ground = ctx.r5.u32, lengthOut = ctx.r6.u32, nearOut = ctx.r7.u32, wayOut = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t foundAs = Call(ctx, base, path_node_find, search, ground);
    const int32_t last = int16_t(foundAs);
    const double zero = Real(kZero);
    // The search never came there: endlessly far
    if (last == -1)
    {
        const double endless = Real(kLargest);
        if (nearOut != 0)
            StoreFloat(nearOut, endless);
        if (wayOut != 0)
            Copy(wayOut, kZeroVector, 12);
        StoreFloat(lengthOut, endless);
        return 0;
    }
    const auto Piece = [&](int32_t which) { return search + uint32_t(which) * kPieceSize + kFirstPiece; };
    const auto Length = [](double x, double y, double z) { return Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))); };
    const uint32_t begin = search + 12, lastPiece = Piece(last), isBlocked = frame.Address(64);

    // Straight, if nothing is in the way
    double length = zero;
    Call(ctx, base, points_test_line, begin, Load32(search + 28), point, ground, 0u, isBlocked);
    if (Load8(isBlocked) == 0)
    {
        const Vector a = ReadVector(begin), b = ReadVector(point);
        const double x = Single(b.x - a.x), y = Single(b.y - a.y), z = Single(b.z - a.z);
        length = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
    }
    else
    {
        // Else goes back piece by piece, and crosses each edge as near as it can, but not too near to its ends
        const uint32_t at = frame.Address(48), from = frame.Address(32), along = frame.Address(0);
        const double margin = Single(Real(search) * Real(kMargin));
        Copy(at, point, 16);
        const auto GoTo = [&](uint32_t to) {
            Call(ctx, base, ai_point_distance_squared, at, to);
            length = Single(Single(std::sqrt(ctx.f1.f64)) + length);
        };
        // Whether this piece has an edge that it goes over. Then goes there
        const auto CrossEdge = [&](uint32_t piece) {
            const uint32_t edge = Load32(piece + 20), bsp = Load16(piece + 18);
            if (Load16(piece + 16) != 0xFFFF || edge == kNone || edge == 0xFFFF || bsp == 0xFFFF)
                return false;
            const uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, bsp), corners = Load32(map + 52),
                entry = Load32(map + 16) + edge * kEdgeSize;
            const uint32_t first = corners + Load16(entry) * kCornerSize, second = corners + Load16(entry + 2) * kCornerSize;
            Call(ctx, base, ai_point_get_world_position, at, from);
            const Vector a = ReadVector(first), b = ReadVector(second), p = ReadVector(from);
            WriteVector(along, {Single(b.x - a.x), Single(b.y - a.y), Single(b.z - a.z)});
            const double x = Single(p.x - a.x), y = Single(p.y - a.y), z = Single(p.z - a.z);
            Call(ctx, base, vector3d_normalize, along);
            const double most = Single(ctx.f1.f64 - margin);
            const Vector d = ReadVector(along);
            // How far along the edge the nearest point is, kept away from both ends
            double t = Single(x * d.x + Single(z * d.z + Single(y * d.y)));
            if (!(t > margin))
                t = margin;
            if (!(t < most))
                t = most;
            const Vector to = {Single(d.x * t + a.x), Single(d.y * t + a.y), Single(d.z * t + a.z)};
            WriteVector(at, to);
            length = Single(Length(Single(to.x - p.x), Single(to.y - p.y), Single(to.z - p.z)) + length);
            return true;
        };
        for (int32_t i = last; i != -1; i = Short(Piece(i) + 2))
        {
            const uint32_t piece = Piece(i);
            if (i == 0)
                GoTo(begin);
            else if (!CrossEdge(piece))
            {
                GoTo(piece + 24);
                Copy(at, piece + 24, 16);
            }
        }
    }
    StoreFloat(lengthOut, length);

    // How near does the last bit come to what it shall stay near?
    if (nearOut != 0)
    {
        double near = zero;
        if (Load8(search + 72) != 0)
        {
            const uint32_t from = frame.Address(0), to = frame.Address(16), nearest = frame.Address(32), middle = search + 32;
            Call(ctx, base, ai_point_get_world_position, lastPiece + 24, from);
            Call(ctx, base, ai_point_get_world_position, point, to);
            Call(ctx, base, segment_closest_point, from, to, middle, nearest);
            const Vector a = ReadVector(nearest), b = ReadVector(middle);
            const double distance = Length(Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)), before = Real(lastPiece + 44);
            near = distance > before ? before : distance;
        }
        StoreFloat(nearOut, near);
    }

    // The direction: turns the list around, so that each piece knows the next one, and goes on until it is far enough from the beginning
    if (wayOut == 0)
        return 1;
    int32_t next = -1;
    for (int32_t i = last; i != -1;)
    {
        const uint32_t piece = Piece(i);
        Store16(piece, uint32_t(next));
        next = i;
        i = Short(piece + 2);
    }
    uint32_t piece = Piece(next);
    double far = zero;
    while (next != -1 && far < Real(kFarEnough))
    {
        piece = Piece(next);
        far = Single(Real(piece + 40) + far);
        next = Short(piece);
    }
    Call(ctx, base, marker_points_vector, begin, next == -1 ? point : piece + 24, wayOut);
    Call(ctx, base, vector3d_normalize, wayOut);
    return 1;
})
