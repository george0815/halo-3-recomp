// Functions for things that hang and swing on objects: antennas, cloth, falling leaves and soft parts ("muffins"); also controls and
// flying guardians.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F2FC0, real_matrix3x3_transpose);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(82156D30, visible_shape_test_ball);
H3_GAME_FUNCTION(821D5BE0, shared_buffer_add_part);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC830, data_array_connect);
H3_GAME_FUNCTION(8225DD88, speed_change_to_stop_at);
H3_GAME_FUNCTION(82335A70, object_attachment_remove);
H3_GAME_FUNCTION(82358938, device_group_set);
H3_GAME_FUNCTION(823592B0, object_begin_effect_or_sound);
H3_GAME_FUNCTION(82366C70, fade_toward_occupancy);
H3_GAME_FUNCTION(82367060, vehicle_get_steering_from_body);
H3_GAME_FUNCTION(823682E8, cloth_draw);
H3_GAME_FUNCTION(82368900, cloth_find_holders);
H3_GAME_FUNCTION(82368E98, cloth_update_points);
H3_GAME_FUNCTION(82369468, cloth_follow_object);
H3_GAME_FUNCTION(82369FC0, cloth_begin_shape);
H3_GAME_FUNCTION(8236CFE8, drip_falls);
H3_GAME_FUNCTION(8245A6E8, vector3d_pack);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kFarSquared = 0x820008D0;  // 0.16: 0.4 units, squared
    constexpr uint32_t kNoText = 0x820009C0;  // an empty text
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // a quarter of a full turn (1.5708)
    constexpr uint32_t kOneByQuarterTurn = 0x82000AD0;  // 1 divided by a quarter turn (0.6366)
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kFullTurn = 0x820249C8;  // a full turn (6.2832)
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kZeroY = 0x8203AA94;  // 0
    constexpr uint32_t kZeroZ = 0x8203AA98;  // 0
    constexpr uint32_t kLookX = 0x8203AACC;  // 1 (nine numbers: a turn that turns nothing)
    constexpr uint32_t kLeftX = 0x8203AAD8;  // 0 (the direction to the left: 0, 1, 0)
    constexpr uint32_t kUpX = 0x8203AAE4;  // 0 (the direction up: 0, 0, 1)
    constexpr uint32_t kUpY = 0x8203AAE8;  // 0
    constexpr uint32_t kUpZ = 0x8203AAEC;  // 1
    constexpr uint32_t kClothName = 0x8204381C;  // the text "cloth"
    constexpr uint32_t kLeafName = 0x8204382C;  // the text "leaf system"
    constexpr uint32_t kMuffinName = 0x82043840;  // the text "muffin"
    constexpr uint32_t kMostTurnChange = 0x82058BD8;  // 19.98: how fast the turning can change
    // for each kind of widget: the function that gives it to another object (64 bytes for each)
    constexpr uint32_t kWidgetMoveFunctions = 0x8273E338;
    constexpr uint32_t kClothPart = 0x8279DCB0;  // the part of memory for the pieces of cloth
    constexpr uint32_t kLeafPart = 0x8279DCBC;  // the part of memory for the leaves
    constexpr uint32_t kMuffinPart = 0x8279DCD8;  // the part of memory for the soft parts
}

// Forgets the list of antennas at the end of the game.
H3_REPLACE_INT(82367538, antennas_dispose, {
    if (TlsSlot(ctx, tls::kAntennas) == 0)
        return ctx.r3.u32;
    Store32(tls::kAntennas + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Deletes an antenna.
//   In:  r3 the antenna
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82367690, antenna_delete, {
    const uint32_t antenna = ctx.r3.u32;
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kAntennas), antenna);
})

// Does nothing.
H3_REPLACE_INT(823676EC, unused_function_823676ec, {
    return ctx.r3.u32;
})

namespace
{
    constexpr uint32_t kClothBytes = 5892;  // the entry of a piece of cloth
    constexpr uint32_t kSoftPart = 3;  // a kind of the things that hang on an object

    // The lists of cloth, leaves and other soft things lie in the block with the game's state, so that a stored game has them, too. This asks for a
    // part of that block and tells the list where it is. `connect` is a function of the game: it is called when the block is somewhere else later
    uint32_t AllocateInGameState(PPCContext& ctx, uint8_t* base, uint32_t part, uint32_t bytes, uint32_t name, uint32_t list, uint32_t connect)
    {
        constexpr uint32_t kPlaceBytes = 24;
        const uint32_t number = Call(ctx, base, shared_buffer_add_part, kMappingStatePart, name, kNoText, bytes, 0u, connect, 0u, 0u),
                       place = kMappingStatePlaces + number * kPlaceBytes;
        // The place is counted from the beginning of the block, which each thread knows
        Call(ctx, base, data_array_connect, Load32(ctx.r13.u32) + list, Load32(place) + TlsSlot(ctx, tls::kGameState));
        Store32(part + 4, number);
        Store32(part + 8, TlsSlot(ctx, tls::kThreadIndex));
        return Load32(place) + TlsSlot(ctx, tls::kGameState);
    }

}

// Asks for memory for the list of antennas, in the block with the game's state.
//   In:  r3 part: gets the number of the part and its owner {.., +4 the number, +8 the thread}
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82368030, antennas_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kConnect = 0x823674A8;  // the game's function game_state_connect_antenna
    return AllocateInGameState(ctx, base, part, size, name, tls::kAntennas, kConnect);
})

// Gives the memory for the list of antennas back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823680D0, antennas_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kAntennas + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Creates a piece of cloth that hangs on an object. It is moved five times at once, so that it doesn't begin with a fall.
//   In:  r3 clothTag: the tag that describes the cloth
//        r4 the object
//   Out: r3 = the cloth, or kNone
H3_REPLACE_INT(82368108, cloth_new, {
    const uint32_t clothTag = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kFirstSteps = 5;
    if (clothTag == kNone || object == kNone)
        return kNone;
    const uint32_t cloth = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kCloth));
    if (cloth == kNone)
        return kNone;
    // {.., +4 the tag, +8 the object, +12 a time, .., +5882 (byte), .., +5888}
    const auto Entry = [&] { return TlsElement(ctx, tls::kCloth, cloth, kClothBytes); };
    const double zero = Real(kZero);
    const uint32_t entry = Entry();
    Store32(entry + 4, clothTag);
    StoreFloat(entry + 12, zero);
    Store32(entry + 8, object);
    Store8(entry + 5882, 0);
    Store32(entry + 5888, kNone);
    // Where does the object hold it? Without such a place there can't be a cloth
    if (!True(Call(ctx, base, cloth_find_holders, cloth)))
    {
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kCloth), cloth);
        return kNone;
    }
    // Its shape first, then without any wind, and at its object
    Call(ctx, base, cloth_begin_shape, cloth);
    SetToZero(Entry() + 3420, 16);
    Call(ctx, base, cloth_follow_object, cloth);
    for (uint32_t i = 0; i < kFirstSteps; ++i)
        Call(ctx, base, cloth_update_points, cloth);
    return cloth;
})

// Deletes a piece of cloth.
//   In:  r3 the cloth
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82368208, cloth_delete, {
    const uint32_t cloth = ctx.r3.u32;
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kCloth), cloth);
})

// Asks for memory for the pieces of cloth at the start of the game: at most eight.
//   Out: r3 = the list
H3_REPLACE_INT(82368220, cloth_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kClothName, 8u, kClothBytes, 0u, kClothPart);
    Store32(tls::kCloth + Load32(ctx.r13.u32), list);
    return list;
})

// Empties the list of pieces of cloth when a new level begins.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82368268, cloth_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kCloth) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kCloth));
})

// Marks the list of pieces of cloth as not in use when a level is left.
H3_REPLACE_INT(82368280, cloth_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kCloth) + 41, 0);
    return ctx.r3.u32;
})

// Gives the list of pieces of cloth back at the end of the game.
//   Out: r3 = a leftover
H3_REPLACE_INT(82368298, cloth_dispose, {
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kCloth) == 0)
        return TlsSlot(ctx, tls::kCloth);
    const uint32_t wasGiven = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kCloth));
    Store32(tls::kCloth + Load32(ctx.r13.u32), 0);
    return wasGiven;
})

// Says whether the material of a piece of cloth has a number of its own at 104.
//   In:  r3 the cloth
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823684D0, cloth_shader_is_see_through, {
    const uint32_t cloth = ctx.r3.u32;
    const uint32_t material = Load32(TagData(Load32(TlsElement(ctx, tls::kCloth, cloth, kClothBytes) + 4)) + 24);
    if (material == kNone)
        return 0;
    return (Load32(Load32(TagData(material) + 44) + 104) != 0 ? 1u : 0u);
})

// Draws a piece of cloth in the fifth way.
//   In:  r4 the cloth
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82368540, cloth_draw_kind_5, {
    const uint32_t cloth = ctx.r4.u32;
    return Call(ctx, base, cloth_draw, cloth, 5u);
})

// Tells where a piece of cloth is, and on which object it hangs.
//   In:  r3 the cloth
//        r4 position: gets the place
//        r5 location: gets the part of the level
//        r6 objectAt: gets the object
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82368550, cloth_get_place, {
    const uint32_t cloth = ctx.r3.u32, position = ctx.r4.u32, location = ctx.r5.u32, objectAt = ctx.r6.u32;
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, kClothBytes);
    Copy(position, entry + 16, 12);
    Store32(objectAt, Load32(entry + 8));
    // The part of the level is that in which the object is
    return Call(ctx, base, object_get_root_location, Load32(entry + 8), location);
})

// Deletes the cloth of a character that has been dead for more than ten seconds; this saves work.
//   In:  r3 the cloth
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82368838, cloth_delete_on_old_body, {
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kBiped = 0, kIsDead = 4;
    const uint32_t object = Load32(TlsElement(ctx, tls::kCloth, cloth, kClothBytes) + 8);
    if (object == kNone)
        return cloth;
    // Only the cloth of characters {.., +168 since when it is dead, .., +276 bits}
    const uint32_t data = Data(ctx, object);
    if (Load8(ObjectEntry(ctx, object) + 3) != kBiped || (Load32(data + 276) & kIsDead) == 0)
        return cloth;
    // The time counts in ticks; +8 is how long one lasts
    const uint32_t ticks = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(data + 168);
    if (!(Single(ToReal(ticks) * Real(TlsSlot(ctx, kGameTime) + 8)) > Real(kTen)))
        return cloth;
    return Call(ctx, base, object_attachment_remove, object, cloth, 1u);
})

// Finds for each point of a piece of cloth the direction that points away from it; the light needs this. It is the average of the
// directions of all triangles that meet there.
//   In:  r3 the cloth
//   Out: r3 = a leftover
H3_REPLACE_INT(82368BF8, cloth_find_normals, {
    constexpr uint32_t kClothSize = 5892;
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1504);
    // The cloth {.., +4 its tag, .., +32 the points: 28 bytes each, they begin with the place, +24 the packed direction}
    // and its tag {.., +100 how many points, .., +112 how many corners of triangles, +116 the corners (2 bytes each, the numbers of points)}
    const uint32_t data = TlsElement(ctx, tls::kCloth, cloth, kClothSize), definition = TagData(Load32(data + 4));
    const auto Point = [&](uint32_t number) { return data + 32 + number * 28; };
    const uint32_t points = Load32(definition + 100), corners = Load32(definition + 112), sums = frame.Address(0);
    const double almostNothing = Real(kAlmostNothing2), one = Real(kOne);
    Call(ctx, base, memory_fill, sums, 0u, points * 12);

    // For each triangle: find its direction, and add it to its three corners
    for (uint32_t i = 0; int32_t(i) < int32_t(corners); i += 3)
    {
        const uint32_t triangle = Load32(definition + 116) + i * 2;
        const uint32_t numbers[] = {SignedShort(triangle), SignedShort(triangle + 2), SignedShort(triangle + 4)};
        const uint32_t from = Point(numbers[0]), second = Point(numbers[1]), third = Point(numbers[2]);
        // Two of its edges
        const double x2 = Single(Real(second) - Real(from)), x3 = Single(Real(third) - Real(from));
        const double y2 = Single(Real(second + 4) - Real(from + 4)), y3 = Single(Real(third + 4) - Real(from + 4));
        const double z2 = Single(Real(second + 8) - Real(from + 8)), z3 = Single(Real(third + 8) - Real(from + 8));
        // Square to both of them (the cross product)
        double x = Single(z3 * y2 - Single(y3 * z2)), y = Single(z2 * x3 - Single(z3 * x2)), z = Single(y3 * x2 - Single(y2 * x3));
        const double length = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        // Make it one long, but not for a triangle that has no size
        if (!(std::fabs(length) < almostNothing))
        {
            const double factor = Single(one / length);
            x = Single(factor * x);
            y = Single(y * factor);
            z = Single(z * factor);
        }
        for (const uint32_t number : numbers)
        {
            const uint32_t sum = sums + number * 12;
            StoreFloat(sum, Single(Real(sum) + x));
            StoreFloat(sum + 4, Single(Real(sum + 4) + y));
            StoreFloat(sum + 8, Single(Real(sum + 8) + z));
        }
    }
    // For each point: make the sum one long, and pack it into four bytes. A point without a direction looks along x
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 100)); ++i)
    {
        const uint32_t sum = sums + i * 12;
        const double x = Real(sum), y = Real(sum + 4), z = Real(sum + 8);
        const double length = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
        const bool hasDirection = !(std::fabs(length) < almostNothing);
        if (hasDirection)
        {
            const double factor = Single(one / length);
            StoreFloat(sum, Single(x * factor));
            StoreFloat(sum + 4, Single(y * factor));
            StoreFloat(sum + 8, Single(z * factor));
        }
        Store32(Point(i) + 24, Call(ctx, base, vector3d_pack, hasDirection ? sum : kLookX));
    }
    return 0;
})

// Keeps a piece of cloth out of the body it hangs on. The body is described by some balls at markers; a point inside of one is moved to
// its edge.
//   In:  r3 the cloth
//   Out: r3 = a leftover
H3_REPLACE_INT(82369298, cloth_push_out_of_balls, {
    // The cloth's tag {.., +40 how many balls, +44 the balls: 8 bytes each {the marker's name, +4 radius}, .., +100 how many points}
    // A marker of an object: 112 bytes, its place at +96. A point of the cloth: 28 bytes, its place first
    constexpr uint32_t kBallSize = 8, kMarkerSize = 112, kPlaceOfMarker = 96, kPoints = 32, kPointSize = 28;
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 992);
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, kClothBytes);
    const uint32_t definition = TagData(Load32(entry + 4));
    const uint32_t isFound = frame.Address(0), markers = frame.Address(16);
    const auto Balls = [&] { return Load32(definition + 44); };
    const auto BallCount = [&] { return Load32(definition + 40); };
    if (int32_t(BallCount()) <= 0)
        return cloth;

    // Where are the balls of the body now? A body can lack a marker
    for (uint32_t ball = 0; int32_t(ball) < int32_t(BallCount()); ++ball)
    {
        Store8(isFound + ball, 0);
        const uint32_t count = Call(ctx, base, object_markers_get, Load32(entry + 8), Load32(Balls() + ball * kBallSize),
            markers + ball * kMarkerSize, 1u, 0u);
        if (int16_t(count) > 0)
            Store8(isFound + ball, 1);
    }

    // Each point of the cloth against each ball
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 100)); ++i)
    {
        const uint32_t point = entry + kPoints + i * kPointSize;
        for (uint32_t ball = 0; int32_t(ball) < int32_t(BallCount()); ++ball)
        {
            if (Load8(isFound + ball) == 0)
                continue;
            const double radius = Real(Balls() + ball * kBallSize + 4);
            double middle[3], toMiddle[3];
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                middle[axis] = Real(markers + ball * kMarkerSize + kPlaceOfMarker + axis * 4);
                toMiddle[axis] = Single(middle[axis] - Real(point + axis * 4));
            }
            const double distanceSquared = Single(toMiddle[1] * toMiddle[1]
                + Single(toMiddle[2] * toMiddle[2] + Single(toMiddle[0] * toMiddle[0])));
            if (!(distanceSquared > Real(kAlmostNothing2)))
            {
                // It is exactly in the middle, so there is no way "straight out". Take it to the side, along y
                const double nothing = Single(radius * Real(kZero));
                StoreFloat(point, Single(middle[0] + nothing));
                StoreFloat(point + 4, Single(middle[1] + radius));
                StoreFloat(point + 8, Single(middle[2] + nothing));
            }
            else if (distanceSquared < Single(radius * radius))
            {
                // It is inside: straight out, until it is as far from the middle as the ball is big
                const double factor = Single(radius / Single(std::sqrt(distanceSquared)));
                for (uint32_t axis = 0; axis < 3; ++axis)
                    StoreFloat(point + axis * 4, Single(Single(Real(point + axis * 4) - middle[axis]) * factor + middle[axis]));
            }
        }
    }
    return ctx.r3.u32;
})

// Moves a piece of cloth with its object: after a jump of the object all points jump, too; the points that are fastened go to their
// markers. At the first time it also looks up which threads hang on fastened points.
//   In:  r3 the cloth
//   Out: r3 = a leftover
H3_REPLACE_INT(82369468, cloth_follow_object, {
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 752);
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, kClothBytes);
    const uint32_t object = Load32(entry + 8);
    const uint32_t definition = TagData(Load32(entry + 4));

    // A cloth is a net of points with threads between them. Each point has 28 bytes: +0 its place, +12 its place before. The number of
    // points and of threads is in the tag
    constexpr uint32_t kObjectPlace = 16, kObjectSpeed = 28, kPoints = 32, kPointBytes = 28;
    constexpr uint32_t kPointCount = 100, kThreadCount = 136, kThreads = 140;
    // Points that are fastened to the object: a list {which point, which marker}, its size, and a bit for each point
    constexpr uint32_t kFastened = 3436, kFastenedCount = 3460, kIsFastened = 3420;
    // The threads that hang on them
    constexpr uint32_t kFastThreads = 3462, kFastThreadsKnown = 5882, kFastThreadCount = 5884, kMostFastThreads = 1210;

    // How far has the object moved since the last time?
    const uint32_t objectData = Data(ctx, object);
    const double x = Real(objectData + 32), y = Real(objectData + 36), z = Real(objectData + 40);
    const double oldX = Real(entry + kObjectPlace), oldY = Real(entry + kObjectPlace + 4), oldZ = Real(entry + kObjectPlace + 8);
    const double dx = Single(oldX - x), dy = Single(oldY - y), dz = Single(oldZ - z);
    // It has jumped: move all points by the same way, so that the cloth doesn't have to fly after it
    if (Single(dy * dy + Single(dz * dz + Single(dx * dx))) > Real(kFarSquared))
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + kPointCount)); ++i)
        {
            const uint32_t point = entry + kPoints + i * kPointBytes;
            StoreFloat(point, Single(Single(x - oldX) + Real(point)));
            StoreFloat(point + 4, Single(Real(point + 4) + Single(y - oldY)));
            StoreFloat(point + 8, Single(Single(z - oldZ) + Real(point + 8)));
            for (uint32_t k = 0; k < 12; k += 4)
                Store32(point + 12 + k, Load32(point + k));
        }
    }

    // Remember the place and the speed of the object
    const uint32_t speed = frame.Address(0);
    uint32_t last = Call(ctx, base, object_get_velocities, object, speed, 0u);
    StoreFloat(entry + kObjectPlace, x);
    StoreFloat(entry + kObjectPlace + 4, y);
    StoreFloat(entry + kObjectPlace + 8, z);
    const double speedX = Real(speed), speedY = Real(speed + 4), speedZ = Real(speed + 8);
    StoreFloat(entry + kObjectSpeed, Single(std::sqrt(Single(speedX * speedX + Single(speedY * speedY + Single(speedZ * speedZ))))));

    // Put the fastened points to their markers. A marker is a named place on the object, and there can be more than one with the same name
    const uint32_t markers = frame.Address(16);
    constexpr uint32_t kMostMarkers = 6, kMarkerBytes = 112, kMarkerPlace = 96;
    auto findMarkers = [&](uint32_t name) { return Call(ctx, base, object_markers_get, Load32(entry + 8), name, markers, kMostMarkers,
        0u); };
    for (uint32_t i = 0; int32_t(i) < Short(entry + kFastenedCount); ++i)
    {
        const uint32_t fastened = entry + kFastened + i * 4;
        uint32_t which = 0;
        // The last point may have a marker with another name
        const uint32_t lastName = Load32(definition + 8);
        const bool isLast = i == uint32_t(Short(entry + kFastenedCount) - 1);
        uint32_t found = lastName != 0 && isLast ? findMarkers(lastName) : 0;
        if (int16_t(found) <= 0)
        {
            found = findMarkers(Load32(definition + 4));
            which = SignedShort(fastened + 2);
        }
        if (int16_t(found) > 0)
        {
            const uint32_t place = markers + which * kMarkerBytes + kMarkerPlace;
            const uint32_t point = SignedShort(fastened);
            for (uint32_t k = 0; k < 12; k += 4)
                Store32(entry + kPoints + point * kPointBytes + k, Load32(place + k));
            const uint32_t bits = entry + kIsFastened + uint32_t(int32_t(point) >> 5) * 4;
            Store32(bits, Load32(bits) | ShiftBit(point & 31));
        }
        last = found;
    }

    // Only once: list the threads that have a fastened point at one of their two ends
    if (Load8(entry + kFastThreadsKnown) != 0)
        return last;
    auto isFastened = [&](uint32_t point) {
        return (Load32(entry + kIsFastened + uint32_t(int32_t(point) >> 5) * 4) & ShiftBit(point & 31)) != 0;
    };
    Store16(entry + kFastThreadCount, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + kThreadCount)); ++i)
    {
        const uint32_t thread = Load32(definition + kThreads) + i * 8;
        const uint32_t count = SignedShort(entry + kFastThreadCount);
        if (int32_t(count) < int32_t(kMostFastThreads) && (isFastened(SignedShort(thread)) || isFastened(SignedShort(thread + 2))))
        {
            Store16(entry + kFastThreadCount, count + 1);
            Store16(entry + kFastThreads + count * 2, i);
        }
    }
    Store8(entry + kFastThreadsKnown, 1);
    return last;
})

// Puts all points of a piece of cloth where its tag says, without speed, and then at its object.
//   In:  r3 cloth: the cloth {.., +4 the tag, .., +16 its place, .., +32 the points, 28 bytes each {where it is, +12 where it was, +24 its
//          normal in one number}}
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82369FC0, cloth_begin_shape, {
    const uint32_t cloth = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPointBytes = 28, kPlaceBytes = 20;
    // {tag: .., +100 how many points, +104 their places, 20 bytes each}
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, kClothBytes), tag = TagData(Load32(entry + 4));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(tag + 100)); ++i)
    {
        // A point has no speed if it was at the same place before
        const uint32_t point = entry + 32 + i * kPointBytes, place = Load32(tag + 104) + i * kPlaceBytes;
        Copy(point, place, 12);
        Copy(point + 12, place, 12);
        Store32(point + 24, Call(ctx, base, vector3d_pack, kLeftX));
    }
    Copy(entry + 16, kZeroVector, 12);
    return Call(ctx, base, cloth_follow_object, cloth);
})

// Asks for memory for the list of pieces of cloth, in the block with the game's state.
//   In:  r3 part: gets the number of the part and its owner {.., +4 the number, +8 the thread}
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(8236A0B8, cloth_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kConnect = 0x823680F0;  // the game's function game_state_connect_cloth
    return AllocateInGameState(ctx, base, part, size, name, tls::kCloth, kConnect);
})

// Gives the memory for the list of pieces of cloth back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236A158, cloth_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kCloth + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Creates a place where leaves fall: around a marker of an object, or around a fixed place.
//   In:  r3 the tag that describes the leaves; r4 the object, or NONE; r5 the fixed place (a matrix), if there is no object
//   Out: r3 = its number, or NONE
H3_REPLACE_INT(8236A190, leaf_system_new, {
    // The tag: +4 the name of the marker, +64 how far around it, +76 how many kinds of leaves, +80 those {.., +4 how often}, 60 bytes each
    constexpr uint32_t kKindSize = 60;
    // Of a place: +4 the object, +8 the tag, +12 the leaves, +2316 the box around it {lowest x, highest x, y .., z ..}, +2340 its middle,
    // +2352 which part of the level, +2360 how often all kinds together
    constexpr uint32_t kPlaceSize = 2380, kLeaves = 12, kLeavesSize = 2304, kBox = 2316, kMiddle = 2340;
    const uint32_t leafTag = ctx.r3.u32, object = ctx.r4.u32, fixedPlace = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    if (leafTag == kNone)
        return kNone;
    const uint32_t made = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLeafSystems));
    if (made == kNone)
        return kNone;
    const uint32_t definition = TagData(leafTag), entry = TlsElement(ctx, tls::kLeafSystems, made, kPlaceSize), middle = entry + kMiddle;

    // No leaves yet. How often do all kinds appear together?
    Call(ctx, base, memory_fill, entry + kLeaves, 0u, kLeavesSize);
    for (int32_t i = 0; i < int32_t(Load32(definition + 76)); ++i)
        StoreFloat(entry + 2360, Single(Real(Load32(definition + 80) + uint32_t(i) * kKindSize + 4) + Real(entry + 2360)));

    // The middle: the marker, or the object itself if it doesn't have that marker, or the fixed place
    if (object == kNone)
        Copy(middle, fixedPlace + 40, 12);
    else if (int16_t(Call(ctx, base, object_markers_get, object, Load32(definition + 4), frame.Address(0), 1u, 0u)) > 0)
        Copy(middle, frame.Address(96), 12);
    else
        Copy(middle, Data(ctx, object) + 32, 12);

    // The box in which they are
    const double radius = Real(definition + 64), zero = Real(kZero);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double at = Real(middle + i * 4);
        StoreFloat(entry + kBox + i * 8, Single(at - radius));
        StoreFloat(entry + kBox + i * 8 + 4, Single(at + radius));
    }
    Store8(entry + 2364, 0);
    for (const uint32_t at : {2368u, 2372u, 2376u, 2356u})
        StoreFloat(entry + at, zero);
    Store32(entry + 4, object);
    Store32(entry + 8, leafTag);
    Call(ctx, base, cluster_reference_from_point, entry + 2352, middle);
    return made;
})

// Asks for memory for the places with leaves at the start of the game: at most 32.
//   Out: r3 = the list
H3_REPLACE_INT(8236A350, leaf_systems_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kLeafName, 32u, 2380u, 0u, kLeafPart);
    Store32(tls::kLeafSystems + Load32(ctx.r13.u32), list);
    return list;
})

// Empties the list of places with leaves when a new level begins.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236A398, leaf_systems_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kLeafSystems) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLeafSystems));
})

// Marks the list of places with leaves as not in use when a level is left.
H3_REPLACE_INT(8236A3B0, leaf_systems_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kLeafSystems) + 41, 0);
    return ctx.r3.u32;
})

// Gives the list of places with leaves back at the end of the game.
//   Out: r3 = a leftover
H3_REPLACE_INT(8236A3C8, leaf_systems_dispose, {
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kLeafSystems) == 0)
        return TlsSlot(ctx, tls::kLeafSystems);
    const uint32_t wasGiven = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kLeafSystems));
    Store32(tls::kLeafSystems + Load32(ctx.r13.u32), 0);
    return wasGiven;
})

// Says whether the leaves of a place must be drawn: not in film scenes, not on an object, and only if the place can be seen and is near
// enough.
//   In:  r3 leafSystem: the place
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8236A418, leaf_system_is_visible, {
    constexpr uint32_t kObject = 4, kTag = 8, kBox = 2316, kMiddle = 2340, kPart = 2352, kRoom = 2353;  // of the place
    constexpr uint32_t kCamera = 195668, kSeenRooms = 195696, kPictureShape = 160;                      // of the view
    constexpr uint32_t kFarthest = 56;                                                                  // in the tag
    const uint32_t leafSystem = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t scenes = TlsSlot(ctx, tls::kCinematics);
    if (scenes != 0 && Load8(scenes + 5) != 0)
        return 0;
    const uint32_t entry = TlsElement(ctx, tls::kLeafSystems, leafSystem, 2380);
    if (Load32(entry + kObject) != kNone || Load8(entry + kPart) == 0xFF)
        return 0;
    // Can the camera see the room at all? The view has 256 bits for each part of the level
    const uint32_t view = Load32(kViewNotesPlace), room = Load8(entry + kRoom);
    const uint32_t seenRooms = view + kSeenRooms + Signed8(Load8(entry + kPart)) * 32;
    if ((Load32(seenRooms + room / 32 * 4) & ShiftBit(room % 32)) == 0)
        return 0;
    // The longest side of the box counts as the radius of a ball around its middle. {the least x, the largest x, the same for y and z}
    const auto Side = [&](uint32_t axis) { return Single(Real(entry + kBox + axis * 8 + 4) - Real(entry + kBox + axis * 8)); };
    const auto Larger = [](double a, double b) { return a > b ? a : b; };
    const double size = Larger(Side(0), Larger(Side(1), Side(2)));
    // Is it too far away?
    const auto Away = [&](uint32_t axis) { return Single(Real(view + kCamera + axis * 4) - Real(entry + kMiddle + axis * 4)); };
    const double x = Away(0), y = Away(1), z = Away(2);
    const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    if (!(Single(distance - size) < Real(TagData(Load32(entry + kTag)) + kFarthest)))
        return 0;
    // Is it in the picture?
    ctx.f1.f64 = size;
    return Call(ctx, base, visible_shape_test_ball, view + kPictureShape, entry + kMiddle) != 0 ? 1 : 0;
})

// Tells where the leaves of a place fall.
//   In:  r3 leafSystem: the place
//        r4 position: gets the place
//        r5 location: gets the part of the level
//        r6 objectAt: gets the object, or kNone
H3_REPLACE_INT(8236AC38, leaf_system_get_place, {
    const uint32_t leafSystem = ctx.r3.u32, position = ctx.r4.u32, location = ctx.r5.u32, objectAt = ctx.r6.u32;
    const uint32_t entry = TlsElement(ctx, tls::kLeafSystems, leafSystem, 2380);
    Copy(position, entry + 2340, 12);
    // The part of the level has two numbers with 16 bits
    Store16(location, Load16(entry + 2352));
    Store16(location + 2, Load16(entry + 2354));
    Store32(objectAt, Load32(entry + 4));
    return ctx.r3.u32;
})

// Asks for memory for the places with leaves, in the block with the game's state.
//   In:  r3 part: gets the number of the part and its owner {.., +4 the number, +8 the thread}
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(8236BDF8, leaf_systems_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kConnect = 0x8236A178;  // the game's function game_state_connect_leaf_system
    return AllocateInGameState(ctx, base, part, size, name, tls::kLeafSystems, kConnect);
})

// Gives the memory for the places with leaves back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236BE98, leaf_systems_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLeafSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Gives the soft parts of an object to another object, for example when a character turns into another one.
//   In:  r3 the object
//        r4 other: the one that gets them
//   Out: r3 = a leftover
H3_REPLACE_INT(8236BED0, object_give_muffins_to, {
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t last = object;
    // The things that hang on an object are a chain {.., +2 (2 bytes) of which kind, +4 which one, +8 the next one}
    for (uint32_t widget = Load32(Data(ctx, object) + 232); widget != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, tls::kWidgets, widget, 12), next = Load32(entry + 8);
        if (Load16(entry + 2) == kSoftPart)
        {
            // Out of the chain of the old object, and to the front of the other one's
            last = Call(ctx, base, object_attachment_remove, object, Load32(entry + 4), 0u);
            const uint32_t firstAt = Data(ctx, other) + 232, first = Load32(firstAt);
            Store32(firstAt, widget);
            const uint32_t kind = SignedShort(entry + 2);
            Store32(entry + 8, first);
            // Each kind may have a function for that
            if (const uint32_t function = Load32(kWidgetMoveFunctions + kind * 64); function != 0)
                last = CallIndirect(ctx, base, function, widget, object, other);
        }
        widget = next;
    }
    return last;
})

// Says whether an object has a soft part.
//   In:  r3 the object
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8236BFB8, object_has_muffin, {
    const uint32_t object = ctx.r3.u32;
    // Look through the chain of things that hang on it {.., +2 (2 bytes) of which kind, .., +8 the next one}
    for (uint32_t widget = Load32(Data(ctx, object) + 232); widget != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, tls::kWidgets, widget, 12);
        if (Load16(entry + 2) == kSoftPart)
            return 1;
        widget = Load32(entry + 8);
    }
    return 0;
})

// Deletes the soft part of an object.
//   In:  r3 muffin: the soft part
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236C0D0, muffin_delete, {
    const uint32_t muffin = ctx.r3.u32;
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kMuffins), muffin);
})

// Asks for memory for the soft parts at the start of the game: at most ten.
//   Out: r3 = the list
H3_REPLACE_INT(8236C0E8, muffins_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kMuffinName, 10u, 6288u, 0u, kMuffinPart);
    Store32(tls::kMuffins + Load32(ctx.r13.u32), list);
    return list;
})

// Empties the list of soft parts when a new level begins.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236C130, muffins_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kMuffins) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kMuffins));
})

// Marks the list of soft parts as not in use when a level is left.
H3_REPLACE_INT(8236C148, muffins_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kMuffins) + 41, 0);
    return ctx.r3.u32;
})

// Gives the list of soft parts back at the end of the game.
//   Out: r3 = a leftover
H3_REPLACE_INT(8236C160, muffins_dispose, {
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kMuffins) == 0)
        return TlsSlot(ctx, tls::kMuffins);
    const uint32_t wasGiven = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kMuffins));
    Store32(tls::kMuffins + Load32(ctx.r13.u32), 0);
    return wasGiven;
})

// Gives soft parts to another object. Each piece looks for its marker there; one without a marker falls off.
//   In:  r3 widget: the soft part as a widget
//        r4 object: the object it was on
//        r5 other: the new object
//   Out: r3 = a leftover
H3_REPLACE_INT(8236C420, muffin_move_to_object, {
    constexpr uint32_t kPieceBytes = 196, kKindBytes = 112, kMatrixBytes = 52, kHasFallen = 4, kTakesPlaceOfMarker = 2;
    const uint32_t widget = ctx.r3.u32, object = ctx.r4.u32, other = ctx.r5.u32;
    GuestFrame frame(ctx, base, 448);
    const uint32_t entry = TlsElement(ctx, tls::kMuffins, Load32(TlsElement(ctx, tls::kWidgets, widget, 12) + 4), 6288);
    const uint32_t definition = TagData(Load32(entry + 6276));
    // The matrix of one part of an object
    const auto PartOf = [&ctx](uint32_t which, uint32_t part) {
        const uint32_t data = Data(ctx, which);
        return data + SignedShort(data + 316) + Signed16(part) * kMatrixBytes;
    };
    Store32(entry + 6280, other);
    // Pieces: {(byte) bits, +1 (byte) their kind, +2 (byte) on which part of the object they are, .., +8 the name of the marker, .., +40 where
    // they are on that part}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load8(entry + 3)); ++i)
    {
        const uint32_t piece = entry + 4 + i * kPieceBytes;
        if ((Load8(piece) & kHasFallen) != 0)
            continue;
        const uint32_t kind = Load32(definition + 48) + Load8(piece + 1) * kKindBytes;
        // Has the other object a place with this name? {which part, +4 its matrix there, ..}
        const uint32_t oldMarker = frame.Address(240), marker = frame.Address(128);
        Call(ctx, base, object_markers_get, object, Load32(piece + 8), oldMarker, 1u, 0u);
        if (int16_t(Call(ctx, base, object_markers_get, other, Load32(piece + 8), marker, 1u, 0u)) <= 0)
        {
            Call(ctx, base, drip_falls, piece, entry, kind);
            continue;
        }
        const uint32_t oldPart = Load8(piece + 2), newPart = Load16(marker);
        Store8(piece + 2, newPart);
        if ((Load16(kind + 2) & kTakesPlaceOfMarker) != 0)
        {
            Call(ctx, base, memory_copy, piece + 40, marker + 4, kMatrixBytes);
            continue;
        }
        // The others stay where they are in the world: from the old part into the world, and from there to the new part
        const uint32_t inWorld = frame.Address(64), toNewPart = frame.Address(0), newMatrix = PartOf(other, newPart);
        Call(ctx, base, matrix4x3_multiply, PartOf(object, oldPart), piece + 40, inWorld);
        Call(ctx, base, matrix4x3_inverse, newMatrix, toNewPart);
        Call(ctx, base, matrix4x3_multiply, toNewPart, inWorld, piece + 40);
    }
    return ctx.r3.u32;
})

// Asks for memory for the list of soft parts, in the block with the game's state.
//   In:  r3 part: gets the number of the part and its owner {.., +4 the number, +8 the thread}
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(8236D388, muffins_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kConnect = 0x8236BEB8;  // the game's function game_state_connect_muffin
    return AllocateInGameState(ctx, base, part, size, name, tls::kMuffins, kConnect);
})

// Gives the memory for the list of soft parts back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8236D428, muffins_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kMuffins + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// A direction in space, and the direction that stands at a right angle on two others
namespace
{
    struct Direction { double x, y, z; };

    Direction RightAngle(const Direction& a, const Direction& b)
    {
        return { Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)), Single(a.x * b.y - Single(a.y * b.x)) };
    }
    Direction LoadDirection(uint32_t address) { return { Real(address), Real(address + 4), Real(address + 8) }; }
    void StoreDirection(uint32_t address, const Direction& direction)
    {
        StoreFloat(address, direction.x);
        StoreFloat(address + 4, direction.y);
        StoreFloat(address + 8, direction.z);
    }
}

// Sets a creature that can walk on walls and ceilings upright: it looks to where it looked before, but level. It turns around its middle,
// so its feet move.
//   In:  r3 unit: the creature
//        r4 matrix: its place and turn {size, +4 forward, +16 left, +28 up, +40 the place}; is changed
//   Out: r3 = a leftover
H3_REPLACE_INT(8236F290, motor_climb_turn_matrix, {
    constexpr uint32_t kBody = 160, kMovesHow = 1218, kOnGround = 1, kGroundUp = 1324;  // in its data; the last: away from the ground
    constexpr uint32_t kHeight = 920;                                                   // in its tag: from the feet to the middle
    constexpr Direction kAhead = { 1.0, 0.0, 0.0 }, kUpwards = { 0.0, 0.0, 1.0 };
    const uint32_t unit = ctx.r3.u32, matrix = ctx.r4.u32, forward = matrix + 4, place = matrix + 40;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t direction = frame.Address(0);
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + kBody) == kNone || Load8(data + kMovesHow) != kOnGround)
        return ctx.r3.u32;

    // The level direction to its left. If it looks straight up or down there is none: then take another one
    const double height = Real(TagData(Load32(data)) + kHeight);
    StoreDirection(direction, RightAngle(kUpwards, LoadDirection(forward)));
    Call(ctx, base, vector3d_normalize, direction);
    const Direction left = ctx.f1.f64 == 0.0 ? RightAngle(kAhead, LoadDirection(forward)) : LoadDirection(direction);

    // From that, the level direction forward. The place in the matrix is lost when the new directions are written, so keep it
    StoreDirection(direction, RightAngle(left, kUpwards));
    Call(ctx, base, vector3d_normalize, direction);
    const uint32_t x = Load32(place), y = Load32(place + 4), z = Load32(place + 8);
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, direction, kUpX);
    Store32(place, x);
    Store32(place + 4, y);
    Store32(place + 8, z);

    // Its place is at its feet. From there to the middle (away from the ground on which it stands), and then straight down again
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Single(Real(data + kGroundUp + i) * height + Real(place + i)));
    const double down = -height, level = Single(down * 0.0);
    StoreFloat(place, Single(Real(place) + level));
    StoreFloat(place + 4, Single(Real(place + 4) + level));
    StoreFloat(place + 8, Single(Real(place + 8) + down));
    return ctx.r3.u32;
})

// Gives a control of the level, such as a switch, what the level says about it.
//   In:  r3 control: the control {.., +552 its own bits, +556 (2 bytes) a number}
//        r4 placement: its place in the level {.., +88 and +92 bits, +96 (2 bytes) that number, from 1 on}
H3_REPLACE_INT(8236F618, control_place, {
    const uint32_t control = ctx.r3.u32, placement = ctx.r4.u32;
    const uint32_t data = Data(ctx, control), bitsAt = data + 552;
    if ((Load32(placement + 92) & 1) != 0)
        Store32(bitsAt, Load32(bitsAt) | 1);
    if ((Load32(placement + 92) & 16) != 0)
        Store32(bitsAt, Load32(bitsAt) | 2);
    // (The original sets the second bit and takes it away again at once)
    const uint32_t bits = Load32(bitsAt) & ~2u;
    Store32(bitsAt, bits);
    Store32(bitsAt, (Load32(placement + 88) & 4) != 0 ? bits | 4 : bits & ~4u);
    Store16(data + 556, uint32_t(Load16(placement + 96)) - 1);
    return ctx.r3.u32;
})

// Somebody uses a control: its group gets a new number, and an effect or a sound begins. If this isn't possible, the effect for "no" is
// played.
//   In:  r3 the control
//   Out: r3 = a leftover
H3_REPLACE_INT(8236F6B8, control_use, {
    const uint32_t control = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, control);
    const uint32_t group = Load32(data + 368);
    const uint32_t definition = TagData(Load32(data));
    uint32_t left = control;
    if (group != kNone)
    {
        const uint32_t bits = Load32(data + 552);
        uint32_t wasDone = 0;
        // Can it be used now?
        if ((bits & 4) == 0 || (bits & 2) == 0)
        {
            const uint32_t kind = SignedShort(definition + 400);
            const double half = Real(kHalf);
            double wanted = 0;
            switch (kind)
            {
            case 0:
                // A switch: from on to off, or from off to on
                if (Real(TlsElement(ctx, tls::kDeviceGroups, group, 12) + 4) > half)
                    wanted = Real(kZero);
                else
                    wanted = Real(kOne);
                break;
            case 1:
                // Only on, or only off
                wanted = Real(kOne);
                break;
            case 2:
                wanted = Real(kZero);
                break;
            default:
                wanted = Real(definition + 404);
                break;
            }
            ctx.f1.f64 = wanted;
            // Tell the group
            const uint32_t wasChanged = Call(ctx, base, device_group_set, control, group);
            left = wasChanged;
            if (True(wasChanged))
            {
                const uint32_t effect = wanted > half ? Load32(definition + 424) : Load32(definition + 440);
                // The sound for "done", or for "not possible"
                const uint32_t wasStarted = Call(ctx, base, object_begin_effect_or_sound, control, effect);
                Store32(data + 552, Load32(data + 552) | 2);
                left = wasStarted;
                wasDone = 1;
            }
        }
        if (!True(wasDone))
            return Call(ctx, base, object_begin_effect_or_sound, control, Load32(definition + 456));
    }
    return left;
})

// Turns the direction in which a vehicle shall go by an angle, to the left or right.
//   In:  r3 input: what the driver does {.., +28 the angle}
//        r4 vehicle: the vehicle {.., +496 the direction}
//        r5 direction: gets the direction (three numbers)
H3_REPLACE_INT(823749F0, vehicle_turn_wish, {
    const uint32_t input = ctx.r3.u32, vehicle = ctx.r4.u32, direction = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, vehicle);
    const double x = Real(data + 496), y = Real(data + 500);
    // Turn the part of it that is level: x and y
    ctx.f1.f64 = Real(input + 28);
    Call(ctx, base, math_cosine);
    const double cosine = ctx.f1.f64;
    ctx.f1.f64 = Real(input + 28);
    Call(ctx, base, math_sine);
    const double sine = ctx.f1.f64;
    // Up and down stays as it is
    StoreFloat(direction + 8, Real(data + 504));
    const double s = Single(sine), c = Single(cosine);
    StoreFloat(direction + 4, Single(s * x + Single(c * y)));
    StoreFloat(direction, Single(c * x - Single(s * y)));
    return input;
})

// Moves a flying guardian in one physics step: it turns to where it looks, and it is pushed in the direction in which it wants to go.
// How strongly depends on the direction: forward, back, to the side.
//   In:  r3 input: +0 and +4 what the pilot does
//        r4 vehicle: the guardian
//        r5 step: the data of this step: +4 its physics, +8 its matrix, +108 its weight
//   Out: r3 = the step
H3_REPLACE_INT(82375370, guardian_step, {
    // In the state of the vehicle for this step
    constexpr uint32_t kPhysics = 4, kMatrix = 8, kWeight = 108, kPoints = 304, kPointSize = 172;
    constexpr uint32_t kIsBoosting = 1 << 4;  // a bit of the vehicle
    const uint32_t input = ctx.r3.u32, vehicle = ctx.r4.u32, step = ctx.r5.u32, matrix = step + kMatrix;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne);
    const double stepSeconds = Real(TlsSlot(ctx, kGameTime) + 8);
    const uint32_t data = Data(ctx, vehicle), definition = TagData(Load32(data));
    // The guardian's numbers in its tag {.., +8 speeds forward, back, +16 pushes with and without input, +24 speeds left, right,
    // +32 pushes to the side with and without input, +40 how strongly it turns, +44 how high above the middle it is pushed}
    const uint32_t facts = Load32(definition + 896);
    const double power = Real(data + 684);  // 1 = it works, less: it is damaged or just starting

    // The engine's force, and how it turns the vehicle: begin with none
    const uint32_t force = frame.Address(64), turning = frame.Address(136);
    for (const uint32_t vector : {force, turning})
    {
        Store32(vector, Load32(kZeroVector));
        Store32(vector + 4, Load32(kZeroY));
        Store32(vector + 8, Load32(kZeroZ));
    }
    const uint32_t movement = frame.Address(152), spin = frame.Address(32), carrierMovement = frame.Address(80), carrierSpin = frame.Address(48);
    Call(ctx, base, object_get_relative_velocities, vehicle, movement, spin, carrierMovement, carrierSpin);

    // Turn the body to where the pilot looks, standing upright
    if (const uint32_t bodyNumber = Load32(data + 160); power == one && bodyNumber != kNone)
    {
        const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (bodyNumber & 0xFFFF) * 144;
        const uint32_t part = Signed8(Load8(body + 12));
        if (int32_t(part) >= 0 && int32_t(part) < int32_t(Load32(body + 36)))
        {
            // The wanted rotation {forward: where the pilot looks, but level; left: up x forward; up}
            const uint32_t wanted = frame.Address(96), toBody = frame.Address(192), difference = frame.Address(240);
            Store32(wanted, Load32(data + 400));
            Store32(wanted + 4, Load32(data + 404));
            StoreFloat(wanted + 8, zero);
            Call(ctx, base, vector3d_normalize_with_fallback, wanted, kLookX);
            const double lookX = Real(wanted), lookY = Real(wanted + 4), lookZ = Real(wanted + 8);
            StoreFloat(wanted + 12, Single(Single(lookZ * zero) - lookY));
            StoreFloat(wanted + 16, Single(lookX - Single(lookZ * zero)));
            StoreFloat(wanted + 20, Single(lookY * zero - Single(lookX * zero)));
            Store32(wanted + 24, Load32(kUpX));
            Store32(wanted + 28, Load32(kUpY));
            Store32(wanted + 32, Load32(kUpZ));
            // How far is it from there, and around which axis?
            const uint32_t quaternion = frame.Address(176), angle = frame.Address(44), axis = frame.Address(80);
            Call(ctx, base, real_matrix3x3_transpose, step + 12, toBody);
            Call(ctx, base, matrix3x3_multiply, wanted, toBody, difference);
            Call(ctx, base, matrix3x3_to_quaternion, difference, quaternion);
            Call(ctx, base, quaternion_get_axis_angle, quaternion, angle, axis);
            // How fast may it turn so that it can stop there in time?
            const double spinNow = Single(Real(axis) * Real(spin) + Single(Real(spin + 4) * Real(axis + 4)
                + Single(Real(spin + 8) * Real(axis + 8))));
            ctx.f1.f64 = Real(step + kWeight);
            ctx.f2.f64 = Real(angle);
            ctx.f3.f64 = Real(kMostTurnChange);
            ctx.f4.f64 = spinNow;
            ctx.f5.f64 = Real(kFullTurn);
            ctx.f6.f64 = zero;
            ctx.f7.f64 = zero;
            Store8(frame.Address(15), 0);  // the last two arguments lie on the stack: not as hard as possible, and the share of the speed
            Store32(frame.Address(20), frame.Address(76));
            Call(ctx, base, speed_change_to_stop_at, 0u, 0u);
            const double change = Single(Real(facts + 40) * ctx.f1.f64);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(spin + i, Single(Real(axis + i) * change + Single(Real(carrierSpin + i) + Real(spin + i))));
            Call(ctx, base, body_part_push, body, part, spin);
        }
    }

    // Where shall it go (the length doesn't count), and how does it move now? Both as seen from the vehicle
    const uint32_t wish = frame.Address(48), speedNow = frame.Address(80);
    Call(ctx, base, vehicle_get_steering_from_body, vehicle, wish);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, movement, speedNow);
    double boost = one;
    if ((Load16(data + 1096) & kIsBoosting) != 0)
    {
        Call(ctx, base, unit_get_boost, vehicle);
        boost = Single(ctx.f1.f64 * Single(Real(definition + 720) - one) + one);
    }

    // Splits a direction into a part forward (less than 0: back) and one to the left (less than 0: right). Both sizes together are 1
    struct Parts { double forward, left; };
    const auto Split = [&](double y, double x) {
        ctx.f1.f64 = y;
        ctx.f2.f64 = x;
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64);
        const double forward = Single(Single(Real(kQuarterTurn) - std::fabs(angle)) * Real(kOneByQuarterTurn));
        return Parts{forward, Single(Single(one - std::fabs(forward)) * (angle > zero ? one : minusOne))};
    };
    // Mixes a number for forward with one for the sides
    const auto Mix = [&](const Parts& parts, double forward, double side) {
        const double mixed = Single(side * std::fabs(parts.left) + Single(forward * std::fabs(parts.forward)));
        return Single(mixed * boost);
    };

    // The fastest speed for this direction, and the push that is needed to get it in one step
    const double wishX = Real(wish), wishY = Real(wish + 4);
    const Parts wishParts = Split(wishY, wishX);
    const double speed = Mix(wishParts, Real(facts + (wishParts.forward > zero ? 8 : 12)), Real(facts + (wishParts.left > zero ? 24 : 28)));
    const double wantedX = Single(speed * wishX), wantedY = Single(speed * wishY);
    const double stepsPerSecond = Single(one / stepSeconds);
    const double pushX = Single(stepsPerSecond * Single(wantedX - Real(speedNow)));
    const double pushY = Single(stepsPerSecond * Single(wantedY - Real(speedNow + 4)));
    const uint32_t push = frame.Address(32);
    StoreFloat(push, pushX);
    StoreFloat(push + 4, pushY);
    StoreFloat(push + 8, zero);
    // But not more than the strongest push for this direction. Without input it brakes, with other numbers
    const bool hasInput = Real(data + 496) != zero || Real(data + 500) != zero;
    const Parts pushParts = hasInput ? Split(wantedY, wantedX) : Split(-pushY, -pushX);
    const double strongest = Mix(pushParts, Real(facts + (hasInput ? 16 : 20)), Real(facts + (hasInput ? 32 : 36)));
    const double squared = Single(pushY * pushY + Single(pushX * pushX));
    if (squared > Single(strongest * strongest))
    {
        const double factor = Single(strongest / Single(std::sqrt(squared)));
        StoreFloat(push, Single(factor * pushX));
        StoreFloat(push + 4, Single(factor * pushY));
        StoreFloat(push + 8, Single(factor * zero));
    }
    Call(ctx, base, matrix4x3_transform_vector, matrix, push, push);
    const double weight = Real(step + kWeight);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(force + i, Single(weight * Real(push + i) + Real(force + i)));

    // How strongly each of its hovering points works, and how well it holds. That depends on how damaged the part of the model is
    const uint32_t partCount = frame.Address(76), partStates = frame.Address(44);
    Call(ctx, base, object_get_node_counts, vehicle, partCount, frame.Address(148), 0u, partStates);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(step + kPhysics) + 60)); ++i)
    {
        // A point in the tag {.., +4 bits, .., +50 (2 bytes) the part of the model, .., +56 how well it holds, for each state of that part}
        const uint32_t point = Load32(Load32(step + kPhysics) + 64) + i * 76, state = step + kPoints + i * kPointSize;
        const uint32_t part = SignedShort(point + 50);
        const bool dependsOnPart = (Load32(point + 4) & 1) != 0 && int32_t(part) >= 0 && int32_t(part) < int32_t(Load32(partCount));
        const uint32_t damage = dependsOnPart ? Signed8(Load8(Load32(partStates) + part * 8 + 1)) : 0;
        StoreFloat(state, power);
        StoreFloat(state + 4, Real(point + 56 + damage * 4));
    }
    StoreFloat(step + 128, Real(input));

    // Push at a point above the middle: the vehicle's place, and from there a bit up
    const uint32_t place = frame.Address(48);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Single(Real(facts + 44) * Real(step + 36 + i) + Real(step + 96 + i)));
    ctx.f1.f64 = zero;
    Call(ctx, base, vehicle_apply_forces, vehicle, step, 0u, 1u, force, turning, place);
    Call(ctx, base, fade_toward_occupancy, step, input + 4);
    return ctx.r3.u32;
})
