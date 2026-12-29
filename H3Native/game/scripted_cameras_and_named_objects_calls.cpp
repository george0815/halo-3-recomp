// Functions for cameras that a script moves, for objects that a level names, and for data that is loaded when it is needed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085C20, resource_set_needed);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8212A3A8, directors_update);
H3_GAME_FUNCTION(8212BCE0, observers_update);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(822918D0, object_get_first_node_place);
H3_GAME_FUNCTION(822AC9D0, tracked_entry_reset);
H3_GAME_FUNCTION(822ACB98, cache_block_move);
H3_GAME_FUNCTION(822AED90, sound_stream_may_start);
H3_GAME_FUNCTION(822BB210, object_teleport);
H3_GAME_FUNCTION(8231C860, named_object_make);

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
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
}

// Moves the scripted camera to a place, in a given time. The place can belong to an object, so that the camera rides along with it.
//   In:  r3 how the camera belongs to the object (see below); r4 where to (3 fractions); r5 the angles: where to look, and how much to lean;
//        r7 which camera point of the level this is, or NONE; r8 the object that the camera belongs to, or NONE;
//        f1 how long the way takes, in seconds (0 = at once)
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822913F8, scripted_camera_move_to, {
    // The place and the directions are: as they are; seen from the object, all three only turned with it; the same, and it also keeps where
    // the object was; every other number: seen from the object, but fixed in the world from now on
    enum : uint32_t { kInWorld = 0, kTurnsWithObject = 1, kKeepsObjectsPlace = 2 };
    // The camera: +1 (byte) and +2 (short) it moves, +20 steps left, +24 the place, +36 ahead, +48 up, +60 the object, +64 (short) the point,
    // +66 (short) how, +68 where the object was, +80 the third direction, at right angles to the other two
    constexpr uint32_t kPlace = 24, kAhead = 36, kUp = 48, kObjectsPlace = 68, kSide = 80;
    const uint32_t how = ctx.r3.u32, position = ctx.r4.u32, angles = ctx.r5.u32, point = ctx.r7.u32, object = ctx.r8.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), matrix = frame.Address(16);
    Store16(camera + 2, 1);
    Store8(camera + 1, 1);
    Store16(camera + 66, how);
    Store16(camera + 64, point);
    Copy(camera + kPlace, position, 12);
    Call(ctx, base, angles_to_forward_and_up, camera + kAhead, camera + kUp, angles);
    // The time as a number of game steps, rounded
    const uint32_t stepsPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store32(camera + 20, ToWhole(Single(ToReal(stepsPerSecond) * seconds + Real(kHalf))));

    // The place was measured from the object: turn it into a place in the world, or keep it as it is
    uint32_t follows = object;
    if (const uint32_t kind = SignedShort(camera + 66); object != kNone && kind != kInWorld)
    {
        const auto Turn = [&](uint32_t what) {
            Call(ctx, base, matrix4x3_transform_vector, matrix, camera + what, camera + what);
        };
        const bool isFixed = kind != kTurnsWithObject && kind != kKeepsObjectsPlace;
        Call(ctx, base, object_get_first_node_place, object, matrix);
        if (isFixed)
            Call(ctx, base, matrix4x3_transform_point, matrix, camera + kPlace, camera + kPlace);
        Turn(kAhead);
        Turn(kUp);
        if (isFixed)
            follows = kNone;
        else
            Turn(kPlace);
        if (kind == kKeepsObjectsPlace)
        {
            Copy(camera + kObjectsPlace, matrix + 40, 12);
            // The third direction: the cross product of the other two
            const auto Cross = [&](uint32_t i, uint32_t j) {
                const uint32_t ahead = camera + kAhead, up = camera + kUp;
                return Single(Real(ahead + i) * Real(up + j) - Single(Real(up + i) * Real(ahead + j)));
            };
            StoreFloat(camera + kSide, Cross(4, 8));
            StoreFloat(camera + kSide + 4, Cross(8, 0));
            StoreFloat(camera + kSide + 8, Cross(0, 4));
            Call(ctx, base, vector3d_normalize, camera + kSide);
        }
    }

    // Let the cameras take over the new place at once
    Store32(camera + 60, follows);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, directors_update);
    ctx.f1.f64 = Real(kTenThousandth);
    return Call(ctx, base, observers_update);
})

// Takes an entry out of everything that knows it. It only passes the call on; a table of functions points here.
//   In:  r3 owner: what keeps the entries
//        r4 entry: which one
//        r5 tells: 1 to tell the others about it
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822ACAA8, tracked_entry_reset_now, {
    const uint32_t owner = ctx.r3.u32, entry = ctx.r4.u32, tells = ctx.r5.u32;
    return Call(ctx, base, tracked_entry_reset, owner, entry, tells);
})

// Moves a block of a cache to another place. It only passes the call on; a table of functions points here.
//   In:  r3 the cache
//        r4 block: which block
//        r5 from: from which page
//        r6 to: to which page
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822ACC70, cache_block_move_now, {
    const uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    return Call(ctx, base, cache_block_move, cache, block, from, to);
})

// Goes through all resources (the large parts of a map, such as pictures and sounds) and marks each one as needed that is ready to be
// used.
//   In:  r3 store: the store of resources
//        r4 user: the lists of the one who needs them
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(822AE110, resources_need_all_ready, {
    const uint32_t store = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t hasChanged = frame.Address(0), present = frame.Address(16), search = frame.Address(20), question = frame.Address(32);
    // {.., +8 the table of all resources, .., +76 where they come from, +80 .., .., +93 (byte) ..}
    BeginTableSearch(search, Load32(store + 8));
    Store8(hasChanged, 0);
    const auto Next = [&] {
        Store32(present, Call(ctx, base, data_iterator_next, search));
        return Load32(present) != 0;
    };
    while (Next())
    {
        // The question {which resource, +4 the same in another form, +8 (byte) its highest bit, +9 (byte), +12, +16 its entry, +20 from where}. In
        // the other form the lower half is divided by two, and the upper half is the other way round
        const uint32_t resource = Load32(search + 4), table = Load32(store + 8);
        Store32(question, resource);
        Store32(question + 4, 0x80000000 | (~(resource >> 16) << 16 & 0x7FFF0000) | (resource >> 1 & 0x7FFF));
        Store8(question + 8, resource >> 31);
        Store8(question + 9, Load8(store + 93));
        Store32(question + 12, store + 80);
        Store32(question + 16, Load32(table + 68) + (resource & 0xFFFF) * 8);
        Store32(question + 20, Load32(store + 76));
        // Only those that are ready
        if (True(Call(ctx, base, sound_stream_may_start, question)))
            Call(ctx, base, resource_set_needed, store, 1u, resource, hasChanged, user);
    }
    return 0;
})

// Makes one of the level's named objects again. If it is still there, it is deleted first, unless a player is part of it.
//   In:  r3 name: the number of the object's name in the level
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BA9F8, object_create_anew, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (int16_t(name) == -1)
        return name;
    // Is there one already?
    if (int16_t(name) >= 0 && int16_t(name) < 2048)
    {
        const uint32_t existing = Load32((Signed16(name) << 2) + TlsSlot(ctx, tls::kNamedObjects));
        if (existing != kNone)
        {
            const uint32_t hasPlayer = Call(ctx, base, object_involves_player, existing);
            if (!True(hasPlayer))
                Call(ctx, base, object_delete, existing);
        }
    }
    return Call(ctx, base, named_object_make, name, 0u, 0u);
})

// Deletes one of the level's named objects, unless a player is part of it.
//   In:  r3 name: the number of the object's name in the level
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BACA8, named_object_delete, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // No name, or none that a level can have (2048 at most)
    if (int16_t(name) == -1)
        return name;
    if (int16_t(name) < 0)
        return name;
    if (int16_t(name) >= 2048)
        return name;
    const uint32_t existing = Load32((Signed16(name) << 2) + TlsSlot(ctx, tls::kNamedObjects));
    if (existing == kNone)
        return name;
    // An object with a player in it stays
    const uint32_t hasPlayer = Call(ctx, base, object_involves_player, existing);
    if (True(hasPlayer))
        return hasPlayer;
    return Call(ctx, base, object_delete, existing);
})

// Calls a function for each of the level's named objects that has a certain text in its name. Scripts use it to make or remove a whole
// group of objects at once.
//   In:  r3 part: the text to look for
//        r4 action: the function; it gets the number of the name, and the text
H3_REPLACE_INT(822BB190, named_objects_do_for_all_containing, {
    const uint32_t part = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The list of names: +176 how many, +180 where they are
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 176)) <= 0)
        return part;
    uint32_t callback = action;
    uint32_t name = 0;
    uint32_t index = 0;
    // Each name takes 36 bytes, and begins with the text
    do
    {
        const uint32_t found = Call(ctx, base, csstrstr, index * 36 + Load32(scenario + 180), part);
        if (found != 0)
            CallIndirect(ctx, base, callback, name, part);
        const uint32_t next = index + 1;
        name = Signed16(next);
        index = Signed16(next);
    } while (int32_t(index) < int32_t(Load32(scenario + 176)));
    return ctx.r3.u32;
})

// Puts an object at one of the level's cutscene flags (places that a script knows by name), looking the way the flag points.
//   In:  r3 the object
//        r4 flag: the number of the flag
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BB498, object_teleport_to_flag, {
    const uint32_t object = ctx.r3.u32, flag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // A flag has 28 bytes: .., +8 the place, +20 two angles for the direction
    const uint32_t flags = Load32(Load32(kScenario) + 1076);
    const uint32_t offset = Signed16(flag) * 28;
    const uint32_t itsFlag = offset + flags;
    Call(ctx, base, vector3d_from_angles, frame.Address(0), itsFlag + 20);
    Call(ctx, base, vector3d_up_perpendicular, frame.Address(0), frame.Address(16));
    return Call(ctx, base, object_teleport, object, itsFlag + 8, frame.Address(0), frame.Address(16), 1u);
})
