// Functions for the feet of walking machines, the choices and numbers for games on the internet, reading pages, and drawing text and
// pictures.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209CFF8, render_model_find_marker_group);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216B840, texture_locate_part);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(82178708, global_slot_mask_claim);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(8218A520, text_place);
H3_GAME_FUNCTION(8218FBB0, picture_draw_with_shader);
H3_GAME_FUNCTION(82191A28, text_read_character);
H3_GAME_FUNCTION(82191BE8, text_drawing_prepare);
H3_GAME_FUNCTION(82191C80, menu_picture_prepare);
H3_GAME_FUNCTION(82191FA8, text_drawer_draw_line);
H3_GAME_FUNCTION(821954E8, chip_counters_are_busy);
H3_GAME_FUNCTION(82195500, chip_counters_copy);
H3_GAME_FUNCTION(821AC628, keyed_handler_find);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(8225A160, object_get_node_body_map);
H3_GAME_FUNCTION(82290508, text_draw_utf8);
H3_GAME_FUNCTION(822DE920, object_collision_setup);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(8246A7F0, letters_draw);
H3_GAME_FUNCTION(8257A920, mantis_get_foot_matrix);
H3_GAME_FUNCTION(8257AFA8, games_choose_next);
H3_GAME_FUNCTION(8257B8E0, experience_get_rank);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr
H3_GAME_FUNCTION(8258F600, game_wcsstr);
H3_GAME_FUNCTION(8258F850, game_iswspace);  // iswspace
H3_GAME_FUNCTION(8258F858, game_iswalnum);
H3_GAME_FUNCTION(8258FE78, game_wcstoul);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(826F5908, library_object_end);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kDrawerFunctions = 0x820010EC;  // the functions of what draws the characters
    constexpr uint32_t kBitsPerPixel = 0x82001EE9;  // how many bits a pixel has, 2 bytes for each kind of picture
    constexpr uint32_t kMostSize = 0x82022850;  // 10.0: the largest size
    constexpr uint32_t kLeastSize = 0x82022DBC;  // 0.1: the smallest size
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kAlmostNo = 0x8202490C;  // 0.0001: a very small number
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: the lowest cosine
    constexpr uint32_t kSpecialCharacters = 0x820330B8;  // how special characters are read
    constexpr uint32_t kForward = 0x8203AACC;  // the usual direction forward
    constexpr uint32_t kLeft = 0x8203AAD8;  // the usual direction to the left
    constexpr uint32_t kFileFunctions = 0x82044674;  // the functions of such a file
    constexpr uint32_t kBaseFunctions = 0x820584E8;  // the functions of the simplest kind
    constexpr uint32_t kOldTimeCounted = 0x827CE028;  // for how long the graphics chip had counted before
    constexpr uint32_t kTimeCounted = 0x827CE02C;  // for how long it has counted
    constexpr uint32_t kOldCounters = 0x827CE030;  // the counters that were read before, 480 bytes
    constexpr uint32_t kCounters = 0x827CE210;  // the counters of the graphics chip that were read last, 480 bytes
    constexpr uint32_t kRankSkills = 0x82809C88;  // which skill each rank needs at least
    constexpr uint32_t kPlaylistsFile = 0x8315FC70;  // the job that gets the file with the playlists (its steps: wanted_file_step)
    constexpr uint32_t kDescriptionsFile = 0x8316584C;  // the job for the descriptions of the playlists ("mhdf")
    constexpr uint32_t kGameSetFile = 0x8316A994;  // the job for the games of the chosen playlist ("gset")
    constexpr uint32_t kRulesRoom = 0x8317F64C;  // the rules of a game that come from the server, 608 bytes
    constexpr uint32_t kDescriptionCount = 0x831925D8;  // how many descriptions there are
    constexpr uint32_t kDescriptions = 0x831925DC;  // the descriptions, 264 bytes each: {number, .., +8 text}
    constexpr uint32_t kGameSet = 0x831967DC;  // the games to choose from: {count, .., +16 the games, 120 bytes each}
    constexpr uint32_t kGameSetFirstLevel = 0x831967EC;  // in it: the level of the first game
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82575E34, do_nothing_5e34, {
    return ctx.r3.u32;
})

// Always gives the same number.
//   Out: r3 = 4096
// (name unconfirmed)
H3_REPLACE_INT(8257E8C0, get_fixed_number_7e8c0, {
    return 4096;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(821414D8, do_nothing_14d8, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 272.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82149A00, slot_272_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(272 + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8214BCEC, do_nothing_bcec, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82167D14, do_nothing_7d14, {
    return ctx.r3.u32;
})

// Empties the tables that tell which objects are in which part of the map.
//   In:  r3 the tables: {two stores, the first entries}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82577758, object_places_reset, {
    const uint32_t tables = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // No part of the map has a first entry
    Call(ctx, base, memory_fill, Load32(tables + 8), kNone, 0x4000u);
    const uint32_t secondStore = Load32(tables + 4);
    Store8(secondStore + 41, 1);
    Call(ctx, base, piece_store_reset, secondStore);
    const uint32_t firstStore = Load32(tables);
    Store8(firstStore + 41, 1);
    return Call(ctx, base, piece_store_reset, firstStore);
})

// Hands the settings of the map to a source of sound that stands in it.
//   In:  r3 object: the source
//        r4 placed: its entry in the scenario: {.., +84 the shape of the room in which it can be heard, +88 its height, +92 and +96 the
//        least and the greatest distance, +100 and +104 two angles, +108 how loud it is outside of the outer one}
H3_REPLACE_INT(82577950, sound_scenery_place, {
    const uint32_t object = ctx.r3.u32, placed = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, object);
    // The object keeps them in the same order
    Store32(data + 352, Load32(placed + 84));
    StoreFloat(data + 356, Real(placed + 88));
    StoreFloat(data + 360, Real(placed + 92));
    StoreFloat(data + 364, Real(placed + 96));
    StoreFloat(data + 368, Real(placed + 100));
    StoreFloat(data + 372, Real(placed + 104));
    Store32(data + 376, Load32(placed + 108));
    return ctx.r3.u32;
})

// Gives an angle of a triangle by the lengths of its sides.
//   In:  f1 opposite: the side opposite the angle
//        f2 side1: one side at it
//        f3 side2: the other one
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_DOUBLE(82579D18, triangle_get_angle, {
    const double side2 = ctx.f3.f64;
    const double side1 = ctx.f2.f64;
    const double opposite = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // The law of cosines: the cosine is (side1 * side1 + side2 * side2 - opposite * opposite) / (2 * side1 * side2)
    const double twiceProduct = Single(Single(side1 * side2) * Real(kTwo));
    double cosine = Real(kZero);  // for a side without a length: a right angle
    if (!(std::fabs(twiceProduct) < Real(kAlmostNo)))
    {
        // Not outside of what a cosine can be
        const double sides = Single(side1 * side1 + Single(side2 * side2));
        cosine = Single(-Single(opposite * opposite - sides) / twiceProduct);
        if (!(cosine > Real(kMinusOne)))
            cosine = Real(kMinusOne);
        else if (!(cosine < Real(kOne)))
            cosine = Real(kOne);
    }
    ctx.f1.f64 = cosine;
    Call(ctx, base, game_acos);
    return Single(ctx.f1.f64);
})

// Tells which feet of a walking machine touch something.
//   In:  r3 definition: the settings for its legs: {.., +16 how many, +20 the legs, 160 bytes each: {group, +1 side, +2 order from the front, +3 it
//        is valid, .., +130 the bone of the foot}}
//        r4 object: the machine
//        r5 group: which of the two groups of legs; they step in turns
//   Out: r3 = a bit for each foot
// (name unconfirmed)
H3_REPLACE_INT(8257A408, mantis_find_feet_on_ground, {
    const uint32_t definition = ctx.r3.u32, object = ctx.r4.u32, group = ctx.r5.u32;
    GuestFrame frame(ctx, base, 496);
    constexpr uint32_t kLegBytes = 160;
    if (!True(Call(ctx, base, object_collision_setup, frame.Address(16), object)))
        return 0;
    // The physics have a body for each bone, or 255 for none
    const uint32_t bodyOfBone = frame.Address(116);
    Call(ctx, base, object_get_node_body_map, frame.Address(112), object);
    // Goes through what the object touches: {.., +4 the object, +8 which part of it, +10 which contact}
    const uint32_t contact = frame.Address(0);
    const auto NextContact = [&]
    {
        Call(ctx, base, object_contact_iterator_next, contact);
        return True(Call(ctx, base, object_contact_iterator_is_valid, contact));
    };
    // Which body of the object is touched there
    const auto TouchedBody = [&]
    {
        const uint32_t whichPhysics = Load32(Data(ctx, Load32(contact + 4)) + 160) & 0xFFFF;
        const uint32_t parts = Load32(Load32(Load32(kPhysicsBodies) + 68) + whichPhysics * 144 + 32);
        const uint32_t contacts = Load32(parts + SignedShort(contact + 8) * 72);
        return Byte(contacts + SignedShort(contact + 10) * 68 + 65);
    };
    uint32_t feet = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 16)); ++i)
    {
        const uint32_t leg = Load32(definition + 20) + i * kLegBytes, bone = SignedShort(leg + 130);
        // {which group, .., +3 it has a foot, .., +130 the bone of the foot, ..}
        if (Load8(leg + 3) == 0 || Signed8(Load8(leg)) != group || bone == kNone)
            continue;
        const int32_t body = Byte(bodyOfBone + bone);
        if (body == -1)
            continue;
        Store16(contact + 8, 0);
        Store16(contact + 10, kNone);
        Store32(contact + 4, object);
        Store8(contact, 0);
        while (NextContact())
            if (TouchedBody() == body)
                feet |= ShiftBit(i);
    }
    return feet;
})

// Works out how the body of a walking machine lies, by the places of its feet.
//   In:  r3 definition: the settings for its legs: {.., +16 how many, +20 the legs, 160 bytes each: {group, +1 side (0 left), +2 order from the
//        front, +3 it is valid, ..}}
//        r4 object: the machine
//        r5 group: which group of legs
//        r6 matrixAt: where to put the matrix, 52 bytes: {size, +4 forward, +16 to the left, +28 up, +40 the place}
//   Out: r3 = 1 if there are enough legs
// (name unconfirmed)
H3_REPLACE_INT(8257A590, mantis_get_matrix_from_feet, {
    const uint32_t definition = ctx.r3.u32, object = ctx.r4.u32, group = ctx.r5.u32, matrixAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    constexpr uint32_t kLegBytes = 160;
    // Which feet are at the four corners? On each side (0 left, 1 right) the leg with the smallest order is the first one, and that with
    // the largest order the last one
    struct Corner { uint32_t leg = kNone; int32_t order = 0; };
    Corner first[2], last[2];
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 16)); ++i)
    {
        const uint32_t leg = Load32(definition + 20) + i * kLegBytes, side = Load8(leg + 1) != 0 ? 1 : 0;
        // Not a valid leg, or one of the other group
        if (Load8(leg + 3) == 0 || Signed8(Load8(leg)) != group)
            continue;
        const int32_t order = Byte(leg + 2);
        if (first[side].leg == kNone || order < first[side].order)
            first[side] = {i, order};
        if (last[side].leg == kNone || order > last[side].order)
            last[side] = {i, order};
    }
    if (first[0].leg == kNone || first[1].leg == kNone || last[0].leg == kNone || last[1].leg == kNone)
        return 0;
    const uint32_t leftFirst = frame.Address(0), rightLast = frame.Address(64), leftLast = frame.Address(128), rightFirst = frame.Address(192);
    Call(ctx, base, mantis_get_foot_matrix, definition, object, first[0].leg, 0u, leftFirst);
    Call(ctx, base, mantis_get_foot_matrix, definition, object, last[0].leg, 0u, leftLast);
    Call(ctx, base, mantis_get_foot_matrix, definition, object, first[1].leg, 0u, rightFirst);
    Call(ctx, base, mantis_get_foot_matrix, definition, object, last[1].leg, 0u, rightLast);

    // Forward is the direction from the last to the first foot of a side. This needs two legs there; the right side counts more
    const uint32_t forward = matrixAt + 4, leftward = matrixAt + 16, up = matrixAt + 28, place = matrixAt + 40;
    const auto Foot = [](uint32_t matrix, uint32_t axis) { return Real(matrix + 40 + axis * 4); };
    const auto LooksAlong = [&](uint32_t firstFoot, uint32_t lastFoot)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(forward + axis * 4, Single(Foot(firstFoot, axis) - Foot(lastFoot, axis)));
    };
    const bool hasLeft = first[0].order != last[0].order, hasRight = first[1].order != last[1].order;
    if (!hasLeft && !hasRight)
        return 0;
    if (hasRight)
        LooksAlong(rightFirst, rightLast);
    else
        LooksAlong(leftFirst, leftLast);
    // To the left is the direction from the middle of the right feet to the middle of the left ones
    const double half = Real(kHalf);
    double leftMiddle[3], rightMiddle[3];
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        leftMiddle[axis] = Single(Single(Foot(leftLast, axis) + Foot(leftFirst, axis)) * half);
        rightMiddle[axis] = Single(Single(Foot(rightLast, axis) + Foot(rightFirst, axis)) * half);
        StoreFloat(leftward + axis * 4, Single(leftMiddle[axis] - rightMiddle[axis]));
    }
    // Make both directions 1 long
    Call(ctx, base, vector3d_normalize_with_fallback, forward, kForward);
    Call(ctx, base, vector3d_normalize_with_fallback, leftward, kLeft);
    // The two need not stand at a right angle: take away from "to the left" what lies along "forward"
    const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8);
    double lx = Real(leftward), ly = Real(leftward + 4), lz = Real(leftward + 8);
    const double along = Single(lx * fx + Single(lz * fz + Single(ly * fy)));
    StoreFloat(leftward, Single(lx - Single(along * fx)));
    StoreFloat(leftward + 4, Single(ly - Single(fy * along)));
    StoreFloat(leftward + 8, Single(lz - Single(fz * along)));
    Call(ctx, base, vector3d_normalize_with_fallback, leftward, kLeft);
    StoreFloat(matrixAt, Real(kOne));
    // Up stands at a right angle to both (the cross product)
    lx = Real(leftward);
    ly = Real(leftward + 4);
    lz = Real(leftward + 8);
    StoreFloat(up, Single(lz * fy - Single(fz * ly)));
    StoreFloat(up + 4, Single(fz * lx - Single(lz * fx)));
    StoreFloat(up + 8, Single(fx * ly - Single(lx * fy)));
    // The place is the middle of the two middles
    for (uint32_t axis = 0; axis < 3; ++axis)
        StoreFloat(place + axis * 4, Single(Single(rightMiddle[axis] + leftMiddle[axis]) * half));
    return 1;
})

// Gives the place of the foot of a leg as a matrix.
//   In:  r3 definition: the settings for its legs
//        r4 object: the machine
//        r5 leg: which leg
//        r7 matrixAt: where to put the matrix
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8257A920, mantis_get_foot_matrix, {
    const uint32_t definition = ctx.r3.u32, object = ctx.r4.u32, leg = ctx.r5.u32, matrixAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // The marker is found by its name (+20 of the leg), and its number in the group (+128)
    const uint32_t legs = Load32(definition + 20);
    const uint32_t data = Data(ctx, object);
    const uint32_t modelTag = Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 12);
    const uint32_t offset = leg * 160;
    const uint32_t legEntry = offset + legs;
    // The marker at the foot.
    const uint32_t markerGroup = Call(ctx, base, render_model_find_marker_group, modelTag, Load32(legEntry + 20));
    const uint32_t markerNumber = SignedShort(legEntry + 128);
    // Bit 0: the leg has a place of its own for the foot (+136); then the place of the marker doesn't count
    const uint32_t bits = Load32(legEntry + 84);
    const uint32_t node = SignedShort(legEntry + 130);
    const uint32_t nodesOffset = SignedShort(data + 316);
    // 16 bytes for each group, 36 bytes for each marker: {.., +4 the place, +16 how it is turned (a quaternion), +32 its size}
    const uint32_t markers = Load32((markerGroup << 4) + Load32(TagData(modelTag) + 64) + 8);
    const uint32_t markerOffset = markerNumber * 36;
    const uint32_t marker = markers + markerOffset;
    const double scale = Real(marker + 32);
    const uint32_t turnY = Load32(marker + 20);
    const uint32_t turnZ = Load32(marker + 24);
    const uint32_t turnW = Load32(marker + 28);
    // The turn
    Store32(frame.Address(0), Load32(marker + 16));
    Store32(frame.Address(4), turnY);
    Store32(frame.Address(8), turnZ);
    Store32(frame.Address(12), turnW);
    StoreFloat(frame.Address(28), scale);
    // The place
    const uint32_t positionAt = (bits & 1) == 0 ? marker + 4 : legEntry + 136;
    const uint32_t z = Load32(positionAt + 8);
    const uint32_t y = Load32(positionAt + 4);
    const uint32_t x = Load32(positionAt);
    Store32(frame.Address(24), z);
    Store32(frame.Address(20), y);
    Store32(frame.Address(16), x);
    // Now the marker as a matrix: {size, +4 nine numbers for the turn, +40 the place}
    Call(ctx, base, matrix3x3_from_quaternion, frame.Address(36), frame.Address(0));
    StoreFloat(frame.Address(32), scale);
    Store32(frame.Address(72), x);
    Store32(frame.Address(76), y);
    Store32(frame.Address(80), z);
    // 52 bytes for each bone
    const uint32_t nodeOffset = node * 52;
    const uint32_t nodePlace = nodeOffset + nodesOffset;
    const uint32_t nodeMatrix = nodePlace + data;
    // The place of the foot in the world.
    Call(ctx, base, matrix4x3_multiply, nodeMatrix, frame.Address(32), matrixAt);
    return nodeMatrix;
})

// Prepares the five files that come from the internet, when the program starts: the playlists, their descriptions, the games of the chosen
// playlist, and the rules and the changed map that somebody wants to play.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8257AA80, online_settings_files_construct, {
    constexpr uint32_t kPlaylistsDownload = 0x831602FC, kPlaylistsData = 0x83160300, kPlaylistsUnpacked = 0x83165838,
        kPlaylistsContent = 0x8316583C, kPlaylistsSize = 0x83165840,
        kDescriptionsDownload = 0x83165ED8, kDescriptionsData = 0x83165EDC, kDescriptionsUnpacked = 0x8316A980, kDescriptionsContent = 0x8316A984,
            kDescriptionsSize = 0x8316A988, kGameSetDownload = 0x8316B020,
        kGameSetData = 0x8316B024, kGameSetUnpacked = 0x8316F4C8, kGameSetContent = 0x8316F4CC, kGameSetSize = 0x8316F4D0,
            kRulesDownload = 0x8316FB64, kRulesData = 0x8316FB68,
        kRulesUnpacked = 0x8317066C, kRulesContent = 0x83170670, kRulesSize = 0x83170674, kMapDownload = 0x83170D08, kMapData = 0x83170D0C,
            kMapUnpacked = 0x8317F63C, kMapContent = 0x8317F640, kMapSize = 0x8317F644;
    GuestFrame frame(ctx, base, 16);
    // Each is a job with room for the file (at most so many bytes). Behind it stand {which download was unpacked, the content, its
    // size}. It counts as unpacked now, so nobody unpacks it before the next download
    Call(ctx, base, wanted_file_construct, kPlaylistsFile, kPlaylistsData, 0x5535u);
    Store32(kPlaylistsFile, kFileFunctions);
    Store32(kPlaylistsContent, 0);
    Store32(kPlaylistsSize, 0);
    Store32(kPlaylistsUnpacked, Load32(kPlaylistsDownload));
    // The descriptions of the playlists
    Call(ctx, base, wanted_file_construct, kDescriptionsFile, kDescriptionsData, 0x4AA1u);
    Store32(kDescriptionsFile, kFileFunctions);
    Store32(kDescriptionsContent, 0);
    Store32(kDescriptionsSize, 0);
    Store32(kDescriptionsUnpacked, Load32(kDescriptionsDownload));
    // The games of the chosen playlist
    Call(ctx, base, wanted_file_construct, kGameSetFile, kGameSetData, 0x44A1u);
    Store32(kGameSetFile, kFileFunctions);
    Store32(kGameSetContent, 0);
    Store32(kGameSetSize, 0);
    Store32(kGameSetUnpacked, Load32(kGameSetDownload));
    // The rules and the map
    Call(ctx, base, wanted_file_construct, kRulesFile, kRulesData, 2817u);
    Store32(kRulesFile, kFileFunctions);
    Store32(kRulesContent, 0);
    Store32(kRulesSize, 0);
    Store32(kRulesUnpacked, Load32(kRulesDownload));
    Call(ctx, base, wanted_file_construct, kMapFile, kMapData, 0xE92Du);
    Store32(kMapFile, kFileFunctions);
    Store32(kMapContent, 0);
    Store32(kMapSize, 0);
    Store32(kMapUnpacked, Load32(kMapDownload));
    Store32(kRulesFromServer, 0);
    // The original does this twice
    Call(ctx, base, memory_fill, kRulesRoom, 0u, 608u);
    Call(ctx, base, memory_fill, kRulesRoom, 0u, 608u);
    // An empty map
    Call(ctx, base, map_variant_construct, kMapFromServer);
    return kOnlineSettings;
})

// Chooses four games from the set of a playlist, for which the players can vote. If there are too few, the rules for the choice are
// relaxed step by step.
//   In:  r3 playerCount: how many players there are
//        r4 mapBits: the sets of maps that all of them have, one bit each
//        r5 choices: where to put the games, 108 bytes each: {the level, +4 the name of the rules, +36 the sum of their file (20 bytes), +56 and +88
//        the same for the map}
//   Out: r3 = 1 if there are four
// (name unconfirmed)
H3_REPLACE_INT(8257B380, game_set_choose_four_games, {
    const uint32_t playerCount = ctx.r3.u32, mapBits = ctx.r4.u32, choices = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1008);
    constexpr uint32_t kChoices = 4, kChoiceSize = 108, kGameSize = 120, kSteps = 4;
    // {the same map may come again, the same rules may come again, both together may come again}. The first step allows nothing, the last one
    // everything
    constexpr uint8_t kWishes[kSteps][3] = {{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {1, 1, 1}};
    const uint32_t wishes = frame.Address(16);
    Call(ctx, base, memory_fill, choices, 0u, kChoices * kChoiceSize);
    if (int32_t(Load32(kGameSet)) <= 0)
        return 0;
    // Which of them can be played? (The answer isn't used)
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kGameSet)); ++i)
        Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(kGameSetFirstLevel + i * kGameSize), frame.Address(32));
    for (uint32_t i = 0; i < kSteps * 3; ++i)
        Store8(wishes + i, kWishes[i / 3][i % 3]);
    for (uint32_t i = 0; i < kChoices; ++i)
    {
        uint32_t game = 0;
        for (uint32_t step = 0; game == 0; ++step)
        {
            // Not even with everything allowed
            if (step == kSteps)
                return 0;
            // The third wish is the ninth argument, which lies on the stack
            const uint32_t wish = wishes + step * 3;
            Store8(frame.Address(7), Load8(wish + 2));
            const uint32_t hasOne = i != 0 ? 1u : 0u;
            game = Call(ctx, base, games_choose_next, choices, i, playerCount, kGameSet, mapBits, hasOne, uint32_t(Load8(wish)),
                uint32_t(Load8(wish + 1)));
        }
        // Copy names and numbers
        const uint32_t choice = choices + i * kChoiceSize;
        Call(ctx, base, csstrncpy, choice + 4, game + 16, 32u);
        Store8(choice + 35, 0);
        Call(ctx, base, memory_copy, choice + 36, game + 48, 20u);
        Call(ctx, base, csstrncpy, choice + 56, game + 68, 32u);
        Store8(choice + 87, 0);
        Call(ctx, base, memory_copy, choice + 88, game + 100, 20u);
        Store32(choice, Load32(game + 12));
    }
    return 1;
})

// Says how far the skills in a match may be apart, by the file with the chosen playlist: how many levels the others may be above or below
// a player of a certain skill.
//   In:  r3 level: the player's skill, from 1 on
//   Out: r3 = how many levels; 50 (that is all) as long as there is no file, or for other kinds of playlists
// (name unconfirmed)
H3_REPLACE_INT(8257B878, playlist_get_skill_distance, {
    const uint32_t level = ctx.r3.u32;
    const uint32_t file = Load32(kOnlineSettings);
    if (file == 0)
        return 0;
    const uint32_t fileState = Load32(file + 60);
    // +60 what kind of playlist it is: only two kinds look at the skill
    if (fileState != 1 && fileState != 3)
        return 50;
    const uint32_t index = level - 1;
    // One byte for each skill. Below 1 counts as 1
    const uint32_t place = int32_t(index) < 0 ? 0 : index;
    return uint32_t(Load8(place + file + 428));
})

// Gives at how many points of experience a player reaches the next grade.
//   In:  r3 points: how many games the player has won
//        r5 skill: the player's highest skill
//   Out: r3 = the points, or -1
// (name unconfirmed)
H3_REPLACE_INT(8257B9B0, experience_get_next_grade, {
    const uint32_t points = ctx.r3.u32, skill = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kRanks = 15, kGrades = 4;
    const uint32_t rankAt = frame.Address(0), pointsAt = frame.Address(4);
    // Which rank does the player have, and how many points count for it?
    Call(ctx, base, experience_get_rank, points, 0u, skill, pointsAt, rankAt, frame.Address(8));
    // The smallest number of points that the player doesn't have yet, among all grades for which the skill is high enough
    const int32_t current = int32_t(Load32(pointsAt));
    uint32_t next = kNone;
    for (uint32_t rank = Load32(rankAt); int32_t(rank) < int32_t(kRanks) - 1; ++rank)
    {
        if (int32_t(Load32(kRankSkills + (rank + 1) * 4)) > int32_t(skill))
            continue;
        for (uint32_t i = 0; i < kGrades; ++i)
            if (const uint32_t limit = Load32(kRankExperience + (rank * kGrades + i) * 4);
                limit != 0 && int32_t(limit) > current && (next == kNone || int32_t(limit) < int32_t(next)))
                next = limit;
    }
    return next;
})

// Makes a number smaller by how good a match is: the file with the chosen playlist has five factors (in percent), for matches of the quality
// 0, 25, 50, 75 and 100 percent. In between it takes a share of both neighbors.
//   In:  r3 value: the number
//        r4 quality: how even the match is, 0 to 100 (match_get_quality)
//   Out: r3 = the result, from 1 to 100
// (name unconfirmed)
H3_REPLACE_INT(8257BD80, playlist_scale_by_quality, {
    const uint32_t value = ctx.r3.u32, quality = ctx.r4.u32;
    const uint32_t factors = Load32(kOnlineSettings) + 540;
    const auto FactorAt = [&](uint32_t quarter) { return Load32(factors + quarter * 4); };
    const auto Limit = [](int32_t percent) { return uint32_t(percent < 1 ? 1 : percent > 100 ? 100 : percent); };
    uint32_t factor = FactorAt(4);
    if (int32_t(quality) < 100)
    {
        // A share of the way from one factor to the next
        const uint32_t quarter = int32_t(quality) < 25 ? 0 : quality / 25;
        const uint32_t before = FactorAt(quarter), way = FactorAt(quarter + 1) - before;
        factor = before + uint32_t(int32_t(way * (quality - quarter * 25)) / 25);
    }
    // Both the factor and what comes out stay between 1 and 100
    return Limit(int32_t(Limit(int32_t(factor)) * value) / 100);
})

// Notes the opponents of a match for one user, who has played with them just now. The list keeps the last 384.
//   In:  r3 user: which user
//        r4 playlist: the number of the playlist
//        r5 players: the numbers of the players, 8 bytes each
//        r6 count: how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8257C2D0, recent_entries_add, {
    const uint32_t user = ctx.r3.u32, playlist = ctx.r4.u32, players = ctx.r5.u32, count = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMost = 384, kEntryBytes = 10, kUserBytes = 4056, kIsKnown = 1;
    const uint32_t files = user * kUserBytes;
    const uint32_t list = (Load8(kUserFilesUsers + files) & kIsKnown) != 0 ? kUserFilesUserOpponents + files : 0;
    // {how many, +4 the entries: {the playlist, +2 the number of the player (8 bytes)}}
    const uint32_t entries = list + 4;
    uint32_t known = Load32(list), last = user;
    // It is full: move the old ones out
    if (const uint32_t tooMany = known + count - kMost; int32_t(tooMany) > 0)
    {
        last = Call(ctx, base, memory_move, entries, entries + tooMany * kEntryBytes, (kMost - tooMany) * kEntryBytes);
        known -= tooMany;
    }
    // Add the new ones at the end
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i, ++known)
    {
        const uint32_t entry = entries + known * kEntryBytes;
        Store16(entry, playlist);
        for (uint32_t j = 0; j < 8; j += 2)
            Store16(entry + 2 + j, Load16(players + i * 8 + j));
    }
    Store32(list, known);
    return last;
})

// Finds the text of a description by its number.
//   In:  r3 the number
//   Out: r3 = the text, or 0
// (name unconfirmed)
H3_REPLACE_INT(8257CF28, playlist_find_description, {
    const uint32_t number = ctx.r3.u32;
    const uint32_t count = Load32(kDescriptionCount);
    // The file with the descriptions isn't there yet
    if (count == 0)
        return 0;
    if (int32_t(count) <= 0)
        return 0;
    // 264 bytes each: {number (2 bytes), .., +8 the text}
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        const uint32_t entry = kDescriptions + index * 264;
        if (Load16(entry) == uint32_t(uint16_t(number)))
            return entry + 8;
    }
    return 0;
})

// Takes an object of a library apart, and gives its memory back if that is wanted.
//   In:  r3 the object
//        r4 options: bit 0 = give the memory back
// (name unconfirmed)
H3_REPLACE_INT(8257EA78, library_object_delete_7ea78, {
    const uint32_t object = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // First its own end, then the memory
    Call(ctx, base, library_object_end, object);
    if ((options & 1) != 0 && object != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Reads a value of a tag in a page: name="value".
//   In:  r3 text: the text from the tag on
//        r4 name: the name of the value
//        r5 valueAt: where to put it
//        r6 size: how many characters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8257F628, page_tag_get_text, {
    const uint32_t text = ctx.r3.u32, name = ctx.r4.u32, valueAt = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // The end of the tag
    const uint32_t tagEnd = Call(ctx, base, game_wcschr, text, uint32_t('>'));
    if (tagEnd == 0)
        return 0;
    const auto SkipSpaces = [&](uint32_t at)
    {
        // 160 is a space where no line may end
        while (Load16(at) == 160 || Call(ctx, base, game_iswspace, uint32_t(Load16(at))) != 0)
            at += 2;
        return at;
    };
    uint32_t found = Call(ctx, base, game_wcsstr, text, name);
    while (found != 0 && found < tagEnd)
    {
        // The word must stand alone: after the name there may be spaces, and then "=" must follow
        uint32_t at = SkipSpaces(found + Call(ctx, base, ustrlen, name) * 2);
        if (Load16(at) != '=')
        {
            // Another word that only begins like this one: look for the next place
            found = Call(ctx, base, game_wcsstr, at, name);
            continue;
        }
        // Behind the "=" there may be spaces, too
        at = SkipSpaces(at + 2);
        const uint32_t quote = Load16(at);
        const int32_t most = int32_t(size - 1);
        int32_t copied = 0;
        const auto CopyLetter = [&]
        {
            Store16(valueAt + uint32_t(copied++) * 2, Load16(at));
            at += 2;
        };
        if (quote == '"' || quote == '\'')
        {
            // Copy up to the same sign as at the beginning
            at += 2;
            while (Load16(at) != quote && copied < most)
                CopyLetter();
        }
        else
        {
            // Without these signs the value is one word: letters and digits
            bool goesOn = Call(ctx, base, game_iswalnum, quote) != 0;
            while (goesOn && copied < most)
            {
                CopyLetter();
                goesOn = Call(ctx, base, game_iswalnum, uint32_t(Load16(at))) != 0;
            }
        }
        Store16(valueAt + uint32_t(copied) * 2, 0);
        return 1;
    }
    return 0;
})

// Reads a value of a tag in a page that is a number to base 16, such as a color: name="#value".
//   In:  r3 text: the text from the tag on
//        r4 name: the name of the value
//        r5 valueAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8257F7D0, page_tag_get_number, {
    const uint32_t text = ctx.r3.u32, name = ctx.r4.u32, valueAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kWideSpace = 160, kBase = 16;
    const uint32_t tagEnd = Call(ctx, base, game_wcschr, text, uint32_t('>'));
    // Only up to the end of this tag, and so not from a text that isn't one
    if (tagEnd == 0)
        return 0;
    const auto IsSpace = [&](uint32_t letter) { return letter == kWideSpace || Call(ctx, base, game_iswspace, letter) != 0; };
    for (uint32_t word = Call(ctx, base, game_wcsstr, text, name); word != 0 && word < tagEnd;)
    {
        uint32_t at = word + Call(ctx, base, ustrlen, name) * 2;
        while (IsSpace(Load16(at)))
            at += 2;
        if (Load16(at) != '=')
        {
            // Another word that only begins like this one: look for the next place
            word = Call(ctx, base, game_wcsstr, at, name);
            continue;
        }
        do
            at += 2;
        while (IsSpace(Load16(at)));
        if (Load16(at) == '"')
            at += 2;
        if (Load16(at) == '#')
            at += 2;
        // 0 can also mean that this wasn't a number; then the library has noted an error
        const uint32_t value = Call(ctx, base, game_wcstoul, at, 0u, kBase);
        if (value == 0 && Load32(Call(ctx, base, crt_errno_address)) != 0)
            return 0;
        Store32(valueAt, value);
        return 1;
    }
    return 0;
})

// Takes a simple object of a library apart, and gives its memory back if that is wanted.
//   In:  r3 the object
//        r4 options: bit 0 = give the memory back
// (name unconfirmed)
H3_REPLACE_INT(8257FF78, library_object_delete_7ff78, {
    const uint32_t object = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // This is what a compiler writes for the end of every object: first its functions, then the memory
    Store32(object, kBaseFunctions);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Fetches what the graphics chip has counted, as soon as it has finished. This is for the measuring tool of the game's makers.
//   In:  r3 work: the state: {.., +16544 which picture, .., +21612 four sets of counters, +21628 the times at which each began and ended, +21632 step
//        (1 begin to count, 2 count), +21636 which set is read, +21640 which one is written, +21644 the last picture}
//   Out: r3 = 1 if there are new ones
// (name unconfirmed)
H3_REPLACE_INT(82146F70, chip_counters_read_back, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPicture = 16544, kSets = 21612, kTimes = 21628, kStep = 21632, kSetToRead = 21636, kSetToWrite = 21640, kLastPicture = 21644;
    constexpr uint32_t kBegins = 1, kCounts = 2, kMostSets = 4;
    // Fetched already for this picture
    if (Load32(work + kPicture) == Load32(work + kLastPicture))
        return 1;
    const uint32_t step = Load32(work + kStep);
    if (step == 0)
        Store32(work + kStep, kBegins);
    if (step != kCounts || Load32(work + kSetToRead) == Load32(work + kSetToWrite))
        return 0;
    const auto Counters = [&] { return Load32(work + kSets + Load32(work + kSetToRead) * 4); };
    if (Call(ctx, base, chip_counters_are_busy, Counters()) != 0)
        return 0;
    // The chip is ready: keep the counters of the last time, and read the new ones
    Call(ctx, base, memory_copy, kOldCounters, kCounters, 480u);
    const uint32_t counters = Counters();
    Store32(kOldTimeCounted, Load32(kTimeCounted));
    Call(ctx, base, chip_counters_copy, counters, kCounters, 0u, 0u);
    const uint32_t set = Load32(work + kSetToRead), times = Load32(work + kTimes) + set * 8;
    Store32(kTimeCounted, Load32(times + 4) - Load32(times));
    // The four sets are used in turns
    Store32(work + kSetToRead, set == kMostSets - 1 ? 0 : set + 1);
    Store32(work + kLastPicture, Load32(work + kPicture));
    return 1;
})

// Notes that a part of the state of the graphics device must be sent again.
//   In:  r3 device: the graphics device
// (name unconfirmed)
H3_REPLACE_INT(82147088, device_note_change_7088, {
    const uint32_t device = ctx.r3.u32;
    Store8(device + 10943, uint32_t(Load8(device + 10943)) | 2);
    return ctx.r3.u32;
})

// Gives the memory of a picture, or of a place in it, for writing.
//   In:  r3 texture: the picture {.., +32 its format, ..}
//        r4 face: which side
//        r5 level: which size of it
//        r6 lockedAt: where to put it: {bytes per line, address}
//        r7 place: 0, or the place in it: {x, y}
//        r8 options: only handed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216B7B0, texture_open_part, {
    const uint32_t texture = ctx.r3.u32, face = ctx.r4.u32, level = ctx.r5.u32, lockedAt = ctx.r6.u32, place = ctx.r7.u32, options = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t memoryAt = frame.Address(0), lineSizeAt = frame.Address(4);
    const uint32_t start = Call(ctx, base, texture_locate_part, texture, face, level, options, memoryAt, lineSizeAt, frame.Address(12),
        frame.Address(8));
    const uint32_t memory = Load32(memoryAt), lineSize = Load32(lineSizeAt);
    uint32_t offset = 0;
    if (place != 0)
    {
        // Whole lines, and then what is in front of it in its own line. The lowest 6 bits of the format say how many bits a point has
        const uint32_t x = Load32(place), y = Load32(place + 4), bitsPerPoint = Load8(kBitsPerPixel + (Load32(texture + 32) & 0x3F) * 2);
        offset = y * lineSize + (bitsPerPoint * x >> 3);
    }
    Store32(lockedAt, lineSize);
    Store32(lockedAt + 4, memory + offset);
    return start;
})

// Draws a picture over the whole view of a player.
//   In:  r3 the view: {.., +384 its height, +386 its width, +396 its left side, +398 its top, .., +404 height and +406 width of the whole
//        picture, .., +10700 which shader}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8218F9D8, picture_draw_whole_view, {
    const uint32_t view = ctx.r3.u32;
    constexpr uint32_t kThirtySecond = 0x82000AE8;  // 0.03125
    constexpr uint32_t kHeight = 384, kWidth = 386, kLeft = 396, kTop = 398, kWholeHeight = 404, kWholeWidth = 406, kPicture = 10700,
        kTargetSize = 80;
    constexpr uint32_t kNeitherTestedNorWritten = 2, kCopyShader = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const double nothing = Real(kZero), one = Real(kOne);
    // Where to draw: the whole view, from 0 to 1. {left, right, top, bottom}
    const uint32_t place = frame.Address(80), part = frame.Address(64);
    StoreFloat(place, nothing);
    StoreFloat(place + 4, one);
    StoreFloat(place + 8, nothing);
    StoreFloat(place + 12, one);
    // Which part of the picture: the four sides of the view, as shares of the whole picture
    const int32_t left = Short(view + kLeft), right = Short(view + kWidth) + left, top = Short(view + kTop), bottom = Short(view + kHeight) + top;
    const int32_t wholeWidth = Short(view + kWholeWidth), wholeHeight = Short(view + kWholeHeight);
    StoreFloat(part, Single(double(left) / wholeWidth));
    StoreFloat(part + 4, Single(double(right) / wholeWidth));
    StoreFloat(part + 8, Single(double(top) / wholeHeight));
    StoreFloat(part + 12, Single(double(bottom) / wholeHeight));
    // (The original turns whole numbers into real ones by way of the memory; what stays there has no meaning)
    Store64(frame.Address(32), uint64_t(int64_t(bottom)));
    Store64(frame.Address(40), uint64_t(int64_t(wholeHeight)));
    Store64(frame.Address(48), uint64_t(int64_t(left)));
    Store64(frame.Address(56), uint64_t(int64_t(right)));
    // Which of the renderer's own pictures it is
    const uint32_t picture = Load32(view + kPicture);
    Call(ctx, base, global_slot_mask_claim, Call(ctx, base, drawing_table_find_entry, kDrawTargets + picture * kTargetSize, picture));
    Call(ctx, base, device_set_low_precision_blend_all);
    // The new picture takes the place of the old one, without mixing
    if (Load32(kBlendWay) != 0)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, device, 0u);
    }
    // Nothing is hidden behind anything here
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, device_set_rectangle, 0u);
    Call(ctx, base, rasterizer_set_depth_mode, kNeitherTestedNorWritten);
    Call(ctx, base, textures_clear_all);
    // Two of the arguments are handed over on the stack
    Store32(frame.Address(20), part);
    Store32(frame.Address(12), place);
    ctx.f1.f64 = one;
    ctx.f2.f64 = one;
    ctx.f3.f64 = one;
    ctx.f4.f64 = Real(kThirtySecond);
    return Call(ctx, base, picture_draw_with_shader, kCopyShader, picture);
})

// Draws a text letter by letter: goes on to the function that does it.
//   In:  r3 drawer: what draws the text
//        r4 direction: only handed on
//        r5 the text
//   Out: r3 = what the function gives back
// (name unconfirmed)
H3_REPLACE_INT(82191968, text_drawer_read_characters, {
    const uint32_t drawer = ctx.r3.u32, direction = ctx.r4.u32, text = ctx.r5.u32;
    return Call(ctx, base, text_draw_utf8, drawer, direction, text);
})

// Reads up to 256 characters from a text.
//   In:  r3 the text
//        r5 charactersAt: where to put them, 4 bytes each
//        r7 countAt: 0, or where to put how many bytes were read
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82191970, text_read_characters, {
    const uint32_t text = ctx.r3.u32, charactersAt = ctx.r5.u32, countAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMost = 256, kMostForOne = 8;
    const uint32_t placeAt = frame.Address(0), countOfSigns = frame.Address(4), countOfBytes = frame.Address(8), signs = frame.Address(16);
    Store32(placeAt, text);
    uint32_t bytesRead = 0, roomLeft = kMost, next = charactersAt;
    const auto TellBytes = [&]
    {
        if (countAt != 0)
            Store32(countAt, bytesRead);
    };
    while (int32_t(roomLeft) > 0)
    {
        // One letter, or a special sign. The function also moves the place in the text on to the next one
        uint32_t last = Call(ctx, base, text_read_character, Load32(placeAt), kSpecialCharacters, placeAt, countOfBytes, signs, kMostForOne,
            countOfSigns);
        const uint32_t signCount = Load32(countOfSigns);
        Store32(next, last);
        // There is no more room for it: end the text here
        if (int32_t(signCount) >= int32_t(roomLeft))
        {
            Store32(next, 0);
            TellBytes();
            return last;
        }
        bytesRead += Load32(countOfBytes);
        // A special sign can stand for several characters
        if (int32_t(signCount) > 1)
            last = Call(ctx, base, memory_copy, next, signs, kMostForOne * 4);
        // The end of the text
        if (Load32(next) == 0)
        {
            TellBytes();
            return last;
        }
        roomLeft -= signCount;
        next += signCount * 4;
    }
    TellBytes();
    return ctx.r3.u32;
})

// Reads one character from a text; a special one can have a function of its own, and can become more than one.
//   In:  r3 the text
//        r4 special: 0, or how special characters are read
//        r5 nextAt: where to put where the text goes on
//        r6 byteCountAt: where to put how many bytes it had
//        r7 charactersAt: where to put the characters
//        r8 room: how many fit
//        r9 countAt: where to put how many there are
//   Out: r3 = the first one
// (name unconfirmed)
H3_REPLACE_INT(82191A28, text_read_character, {
    const uint32_t text = ctx.r3.u32, special = ctx.r4.u32, nextAt = ctx.r5.u32, byteCountAt = ctx.r6.u32, charactersAt = ctx.r7.u32;
    const uint32_t room = ctx.r8.u32, countAt = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t first = Load8(text);
    const uint32_t next = text + 1;
    Store32(frame.Address(4), next);
    Store32(frame.Address(12), 1);
    uint32_t goesOnAt = 0;
    // The first letter of a special sign.
    // The first letter of a special sign (it is |, as in |n for a new line)
    if (special != 0 && Load16(special) == first)
    {
        const uint32_t second = Load8(text + 1);
        Store8(frame.Address(0), 0);
        Store32(frame.Address(8), 0);
        const uint32_t character = Call(ctx, base, keyed_handler_find, uint32_t(uint16_t(Signed8(second))), special, frame.Address(0),
            frame.Address(8), 0u);
        const uint32_t readFunction = Load32(frame.Address(8));
        Store32(charactersAt, character);
        // A function reads this kind of sign.
        // A function reads this kind of sign, and says where it ends
        if (readFunction != 0)
        {
            CallIndirect(ctx, base, readFunction, text, frame.Address(4), charactersAt, room, frame.Address(12), first);
            goesOnAt = Load32(frame.Address(4));
        }
        // A known sign: it has two letters
        else if (Load8(frame.Address(0)) != 0)
            goesOnAt = Load32(frame.Address(4)) + 1;
        else
            goesOnAt = Load32(frame.Address(4));
    }
    else
    {
        // The game has no letters above 127 here: show a small square
        const uint32_t plainCharacter = first > 127 ? 9633 : first;
        Store32(charactersAt, plainCharacter);
        goesOnAt = next;
    }
    Store32(nextAt, goesOnAt);
    const uint32_t characterCount = Load32(frame.Address(12));
    Store32(byteCountAt, goesOnAt - text);
    Store32(countAt, characterCount);
    return Load32(charactersAt);
})

// Draws a text on the screen.
//   In:  r3 drawer: the settings of the text: {.., +24 shadow, .., +60 size, .., +256 the line that is collected}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82191B20, text_drawer_draw, {
    const uint32_t drawer = ctx.r3.u32, text = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    ctx.f1.f64 = Real(drawer + 60);
    const uint32_t isReady = Call(ctx, base, text_drawing_prepare, drawer, (Load32(drawer + 24) != 0 ? 1u : 0u));
    if (!True(isReady))
        return 0;
    Store32(frame.Address(16), kDrawerFunctions);
    SetToZero(frame.Address(20), 12);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    // The text is taken apart into characters; each comes to text_drawer_add_character
    const uint32_t drawn = Call(ctx, base, text_place, drawer, frame.Address(16), text);
    // Draw what is still collected
    Call(ctx, base, text_drawer_draw_line, drawer);
    // Take the picture with the letters away from the chip
    if (Load8(Load32(kTextPicture)) != 0)
    {
        Store32(frame.Address(0), kNone);
        Call(ctx, base, device_choose_texture, 0u, frame.Address(0));
    }
    return drawn;
})

// Prepares drawing text: the picture with the letters, the size and the shadow.
//   In:  r4 hasShadow: 1 = with a shadow
//        f1 size: how large
//   Out: r3 = 1 if the picture is ready
// (name unconfirmed)
H3_REPLACE_INT(82191BE8, text_drawing_prepare, {
    const double size = ctx.f1.f64;
    const uint32_t hasShadow = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The picture with the letters isn't loaded
    if (Load8(Load32(kTextPicture)) == 0)
        return 0;
    const uint32_t isReady = Call(ctx, base, menu_picture_prepare);
    Store32(frame.Address(0), Load32(Load32(kTextPicture) + 40));
    Call(ctx, base, device_choose_texture, 0u, frame.Address(0));
    // The size stays between 0.1 and 10
    const double least = Real(kLeastSize), most = Real(kMostSize);
    Store8(kTextHasShadow, hasShadow);
    StoreFloat(Load32(kTextPicture) + 24, size > least ? (size < most ? size : most) : least);
    return isReady;
})

// Chooses one of the pairs of shaders for menus.
//   In:  r3 pair: which pair
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82191E70, menu_shaders_choose, {
    const uint32_t pair = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t offset = pair << 2;
    Call(ctx, base, device_set_pixel_shader, Load32(kGraphicsDevice), Load32(kMenuPixelShaders + offset));
    return Call(ctx, base, device_set_vertex_shader, Load32(kGraphicsDevice), Load32(kMenuVertexShaders + offset));
})

// Hands a character on to the object that draws it.
//   In:  r4 target: the object
//        r5 first, r6 second, r7 last: what the object gets. What they mean isn't known
//   Out: r3 = what the function gives back
// (name unconfirmed)
H3_REPLACE_INT(82191EB0, text_drawer_call_slot_20, {
    const uint32_t target = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, last = ctx.r7.u32;
    return CallMethod(ctx, base, target, 20, first, second, 0u, 0u, 0u, last);
})

// Adds a character to the line that is collected. If the color or the height changes, or the line is full, that line is drawn first.
//   In:  r3 drawer: the state: {.., +256 color, +260 x, +264 y, +268 how many characters, +272 the characters}
//        r6 character
//        r7 color
//        f1 x and f2 y: where on the screen
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82191EE0, text_drawer_add_character, {
    const uint32_t drawer = ctx.r3.u32, character = ctx.r6.u32 & 0xFF, color = ctx.r7.u32;
    const double x = ctx.f1.f64, y = ctx.f2.f64;
    constexpr uint32_t kMostCharacters = 255, kFirstLetter = 32, kLastLetter = 126, kQuestionMark = 63;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t line = ToWhole(y);
    const bool goesOn = Load32(drawer + 256) == color && Load32(drawer + 264) == line;
    // Another color or height, or no room: draw what is there, and begin a new line here
    uint32_t last = drawer;
    if (!goesOn || Load32(drawer + 268) == kMostCharacters)
    {
        last = Call(ctx, base, text_drawer_draw_line, drawer);
        Store32(drawer + 256, color);
        Store32(drawer + 264, line);
        Store32(drawer + 260, ToWhole(x));
    }
    // The picture with the letters has only the characters 32 to 126; for others it shows "?"
    const uint32_t shown = character < kFirstLetter || character > kLastLetter ? kQuestionMark : character;
    Store8(drawer + 272 + Load32(drawer + 268), shown);
    Store32(drawer + 268, Load32(drawer + 268) + 1);
    return last;
})

// Draws the line that is collected, and begins a new one.
//   In:  r3 drawer: the state: {.., +256 color, +260 x, +264 y, +268 count, +272 the characters}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82191FA8, text_drawer_draw_line, {
    const uint32_t drawer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t last = drawer;
    if (int32_t(Load32(drawer + 268)) > 0)
    {
        // The end of the text
        const uint32_t text = drawer + 272, count = Load32(drawer + 268) + 1;
        Store8(text + count - 1, 0);
        // The ninth argument lies on the stack
        Store8(frame.Address(7), 1);
        Store32(drawer + 268, count);
        last = Call(ctx, base, letters_draw, Load32(kTextPicture), Load32(drawer + 260), Load32(drawer + 264), 0u, 0u, Load32(drawer + 256), text,
            count);
    }
    // Nothing is collected now
    Store32(drawer + 256, 0);
    Store32(drawer + 264, 0);
    Store32(drawer + 268, 0);
    return last;
})
